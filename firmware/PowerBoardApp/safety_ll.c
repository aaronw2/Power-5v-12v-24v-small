// PowerBoardApp - low-level safety (see safety_ll.h)
//
// RTC slow memory map (CONFIG_ULP_COPROC_RESERVE_MEM = 512 bytes):
//   words 0..111   ULP program
//   words 112..119 data shared with the main program (lower 16 bits used)
//
// RTC pads on the ESP32-S3: RTC GPIO n = GPIO n for 0..21. Each pad's
// register is RTC_IO base + 0x84 + 4 * n with MUX_SEL in bit 19 (1 = RTC IO)
// and FUN_SEL in bits 18:17 (0 = RTC GPIO).
#include "safety_ll.h"

#include <string.h>

#include "esp_attr.h"
#include "esp_rom_sys.h"
#include "driver/rtc_io.h"
#include "hal/wdt_hal.h"
#include "soc/gpio_reg.h"
#include "soc/gpio_sig_map.h"
#include "soc/io_mux_reg.h"
#include "soc/rtc_io_reg.h"
#include "soc/sens_reg.h"
#include "soc/soc.h"
#include "ulp.h"
#include "ulp_common.h"

#define PROG_WORDS 112
#define DATA_WORD 112
#define MUX_BIT 19
#define PAD_REG(n) (DR_REG_RTCIO_BASE + 0x84 + 4 * (n))
#define OUT_S RTC_GPIO_OUT_DATA_W1TS_S  // same for W1TS and W1TC
#define DATA ((volatile uint32_t *)(SOC_RTC_DATA_LOW) + DATA_WORD)

// D_V12: 1 while +12V is up, so the DRV81646 chain can be clocked.
enum { D_HB, D_LAST, D_MISS, D_GRACE, D_TRIP, D_HOT, D_MAGIC, D_V12 };
#define MAGIC 0x5AFE

// Labels for the ULP program
enum { L_SAME = 1, L_NOGRACE, L_TEMP, L_TEMPOK, L_END, L_TRIP, L_HOLD, L_NO5V };

// DRV81646 SDI byte "write, all four outputs off": CH4..1 = 0, R/W = 1,
// parity P2 = 0, P1 = 0, P0 = B5^B4^B3 = 1.
// DRV81646 write frame, every channel off: CH4..1 = 0, R/W = 1, parity
// P2..P0 = 001 by SLVSI23A 6.4.3.1 (formula and EVM code). Checked at every
// start-up through SPISTAT (boardClearDrivers()).
#define DRV_ALL_OFF 0x09

// Copies used from the interrupt (DRAM, not flash).
static DRAM_ATTR safety_pins_t pins;
static DRAM_ATTR volatile bool armed;
static DRAM_ATTR bool haveData;
static DRAM_ATTR bool running;
static int progWords;

static uint16_t data(int i) {
  return DATA[i] & 0xFFFF;
}

void safetyLlStop(void) {
  ulp_timer_stop();
  running = false;
  haveData = data(D_MAGIC) == MAGIC;
  DATA[D_V12] = 0;  // after a reset 12 V is off (EN_12V pulled down)
}

void safetyLlDriversPowered(bool on) {
  DATA[D_V12] = on;
}

bool safetyLlDataValid(void) {
  return haveData;
}
uint16_t safetyLlTrip(void) {
  return haveData ? data(D_TRIP) : 0;
}
uint16_t safetyLlMisses(void) {
  return haveData ? data(D_MISS) : 0;
}
bool safetyLlRunning(void) {
  return running;
}
int safetyLlProgramWords(void) {
  return progWords;
}

void safetyLlHeartbeat(void) {
  DATA[D_HB] = (DATA[D_HB] + 1) & 0xFFFF;
}
void safetyLlGrace(uint16_t periods) {
  DATA[D_GRACE] = periods;
}
void safetyLlClearTrip(void) {
  DATA[D_HOT] = 0;
  DATA[D_MISS] = 0;
  DATA[D_TRIP] = SAFETY_TRIP_NONE;
}

// Prepare a pad for the RTC IO mux without switching to it: output level,
// output enable and function. The ULP (or the interrupt) only flips MUX_SEL.
static void presetPad(uint8_t n, int level) {
  REG_WRITE(level ? RTC_GPIO_OUT_W1TS_REG : RTC_GPIO_OUT_W1TC_REG,
            BIT(OUT_S + n));
  REG_WRITE(RTC_GPIO_ENABLE_W1TS_REG, BIT(RTC_GPIO_ENABLE_W1TS_S + n));
  CLEAR_PERI_REG_MASK(PAD_REG(n), 3u << 17);  // FUN_SEL = RTC GPIO
}

bool safetyLlStart(const safety_pins_t *p, uint32_t periodMs, uint16_t hbLimit,
                   uint16_t hotLimit) {
  pins = *p;
  ulp_timer_stop();
  running = false;
  SET_PERI_REG_MASK(SENS_SAR_PERI_CLK_GATE_CONF_REG, SENS_IOMUX_CLK_EN);
  presetPad(p->en36, 0);
  presetPad(p->en12, 0);
  presetPad(p->en5, 0);
  presetPad(p->cs, 1);
  presetPad(p->mosi, 1);
  presetPad(p->sck, 0);

  // TMP102 ALERT as an RTC input with a pull-up, read by the ULP. The main
  // program reads it with rtc_gpio_get_level().
  rtc_gpio_init((gpio_num_t)p->alert);
  rtc_gpio_set_direction((gpio_num_t)p->alert, RTC_GPIO_MODE_INPUT_ONLY);
  rtc_gpio_pullup_en((gpio_num_t)p->alert);
  rtc_gpio_pulldown_dis((gpio_num_t)p->alert);

  for (int i = 0; i <= D_V12; i++) DATA[i] = 0;
  DATA[D_MAGIC] = MAGIC;

  ulp_insn_t prog[PROG_WORDS + 16];
  int n = 0;

  // ---- Every period: heartbeat, then the temperature alert ----
  const ulp_insn_t head[] = {
      I_MOVI(R3, DATA_WORD),
      I_LD(R0, R3, D_TRIP),
      M_BG(L_HOLD, 0),  // already tripped: keep the power off

      I_LD(R1, R3, D_HB),
      I_LD(R2, R3, D_LAST),
      I_ST(R1, R3, D_LAST),
      I_SUBR(R0, R1, R2),
      M_BXZ(L_SAME),  // no new heartbeat
      I_MOVI(R0, 0),
      I_ST(R0, R3, D_MISS),
      M_BX(L_TEMP),

      M_LABEL(L_SAME),
      I_LD(R0, R3, D_GRACE),
      M_BL(L_NOGRACE, 1),
      I_SUBI(R0, R0, 1),  // a long stall was announced: use it up
      I_ST(R0, R3, D_GRACE),
      M_BX(L_TEMP),
      M_LABEL(L_NOGRACE),
      I_LD(R0, R3, D_MISS),
      I_ADDI(R0, R0, 1),
      I_ST(R0, R3, D_MISS),
      M_BL(L_TEMP, hbLimit),
      I_MOVI(R0, SAFETY_TRIP_HEARTBEAT),
      I_ST(R0, R3, D_TRIP),
      M_BX(L_TRIP),

      M_LABEL(L_TEMP),
      I_RD_REG(RTC_GPIO_IN_REG, RTC_GPIO_IN_NEXT_S + p->alert,
               RTC_GPIO_IN_NEXT_S + p->alert),
      M_BG(L_TEMPOK, 0),  // high = not over the shutdown temperature
      I_LD(R0, R3, D_HOT),
      I_ADDI(R0, R0, 1),
      I_ST(R0, R3, D_HOT),
      M_BL(L_END, hotLimit),
      I_MOVI(R0, SAFETY_TRIP_TEMP),
      I_ST(R0, R3, D_TRIP),
      M_BX(L_TRIP),
      M_LABEL(L_TEMPOK),
      I_MOVI(R0, 0),
      I_ST(R0, R3, D_HOT),
      M_LABEL(L_END),
      I_HALT(),

      // ---- Trip: one SPI frame turning every DRV81646 output off ----
      // The ULP can't use the SPI peripheral; switching the pads to the RTC
      // IO mux overrides it, and the ULP clocks the frame itself. U502 is
      // reached through U501, so this goes before 12 V is cut. Without
      // +12V the chain is unpowered (U501 has no other supply): no frame.
      M_LABEL(L_TRIP),
      I_LD(R0, R3, D_V12),
      M_BL(L_HOLD, 1),
      I_WR_REG_BIT(PAD_REG(p->cs), MUX_BIT, 1),
      I_WR_REG_BIT(PAD_REG(p->mosi), MUX_BIT, 1),
      I_WR_REG_BIT(PAD_REG(p->sck), MUX_BIT, 1),
      I_WR_REG_BIT(RTC_GPIO_OUT_W1TC_REG, OUT_S + p->cs, 1),
      I_DELAY(40),  // > 1 us before the first clock
  };
  memcpy(prog, head, sizeof head);
  n = sizeof head / sizeof head[0];

  // Bits MSB first, data changed after the rising edge (as DRV81646.cpp).
  int level = 1;  // MOSI idles high
  for (int b = 0; b < 8 * p->drvDevices; b++) {
    int bit = DRV_ALL_OFF >> (7 - b % 8) & 1;
    prog[n++] = (ulp_insn_t)I_WR_REG_BIT(RTC_GPIO_OUT_W1TS_REG, OUT_S + p->sck, 1);
    if (bit != level) {
      prog[n++] = (ulp_insn_t)I_WR_REG_BIT(
          bit ? RTC_GPIO_OUT_W1TS_REG : RTC_GPIO_OUT_W1TC_REG, OUT_S + p->mosi, 1);
      level = bit;
    }
    prog[n++] = (ulp_insn_t)I_WR_REG_BIT(RTC_GPIO_OUT_W1TC_REG, OUT_S + p->sck, 1);
  }
  if (level != 1)
    prog[n++] = (ulp_insn_t)I_WR_REG_BIT(RTC_GPIO_OUT_W1TS_REG, OUT_S + p->mosi, 1);

  // ---- Rails off and held: 36 V, 12 V, then 5 V unless it was the heat ----
  const ulp_insn_t tail[] = {
      I_WR_REG_BIT(RTC_GPIO_OUT_W1TS_REG, OUT_S + p->cs, 1),
      I_DELAY(200),  // the outputs latch after nSCS rises

      M_LABEL(L_HOLD),
      I_WR_REG_BIT(RTC_GPIO_OUT_W1TC_REG, OUT_S + p->en36, 1),
      I_WR_REG_BIT(PAD_REG(p->en36), MUX_BIT, 1),
      I_WR_REG_BIT(RTC_GPIO_OUT_W1TC_REG, OUT_S + p->en12, 1),
      I_WR_REG_BIT(PAD_REG(p->en12), MUX_BIT, 1),
      I_LD(R0, R3, D_TRIP),
      M_BE(L_NO5V, SAFETY_TRIP_TEMP),
      I_WR_REG_BIT(RTC_GPIO_OUT_W1TC_REG, OUT_S + p->en5, 1),
      I_WR_REG_BIT(PAD_REG(p->en5), MUX_BIT, 1),
      M_LABEL(L_NO5V),
      I_HALT(),
  };
  memcpy(prog + n, tail, sizeof tail);
  n += sizeof tail / sizeof tail[0];

  size_t size = n;
  if (ulp_process_macros_and_load(0, prog, &size) != ESP_OK ||
      size > PROG_WORDS)
    return false;
  progWords = size;
  ulp_set_wakeup_period(0, periodMs * 1000);
  running = ulp_run(0) == ESP_OK;
  haveData = true;
  return running;
}

// ---- Power cut (interrupt-safe: registers, DRAM and ROM calls only) ----
static IRAM_ATTR void pinOut(uint8_t n, int level) {
  REG_WRITE(level ? GPIO_OUT_W1TS_REG : GPIO_OUT_W1TC_REG, BIT(n));
}

// Take a pin from the SPI peripheral (or anything else) back to plain GPIO
// output: IO MUX function GPIO, GPIO matrix output = GPIO_OUT.
static IRAM_ATTR void pinTake(uint8_t n) {
  REG_SET_FIELD(REG_IO_MUX_BASE + 4 + 4 * n, MCU_SEL, PIN_FUNC_GPIO);
  REG_WRITE(GPIO_FUNC0_OUT_SEL_CFG_REG + 4 * n, SIG_GPIO_OUT_IDX);
  REG_WRITE(GPIO_ENABLE_W1TS_REG, BIT(n));
}

void IRAM_ATTR safetyLlCutNow(uint16_t reason, bool cut5v) {
  // 1. Every DRV81646 output off. The SPI driver can't be used from an
  //    interrupt (and the stuck program may hold the bus), so the pins are
  //    taken from the SPI peripheral and the one frame is clocked by hand,
  //    in SPI mode 1 as DRV81646::transfer() does it. Only with +12V up:
  //    U501 has no other supply, and U502 is reached through it.
  if (!(DATA[D_V12] & 1)) {
    safetyLlHoldRails(reason, cut5v);
    return;
  }
  pinOut(pins.sck, 0);
  pinOut(pins.mosi, 1);
  pinOut(pins.cs, 1);
  pinTake(pins.sck);
  pinTake(pins.mosi);
  pinTake(pins.cs);
  esp_rom_delay_us(2);
  pinOut(pins.sck, 0);
  pinOut(pins.mosi, 1);
  pinOut(pins.cs, 0);
  esp_rom_delay_us(3);
  for (int d = 0; d < pins.drvDevices; d++)
    for (int i = 7; i >= 0; i--) {
      pinOut(pins.sck, 1);
      pinOut(pins.mosi, DRV_ALL_OFF >> i & 1);
      esp_rom_delay_us(2);
      pinOut(pins.sck, 0);
      esp_rom_delay_us(2);
    }
  pinOut(pins.mosi, 1);
  esp_rom_delay_us(2);
  pinOut(pins.cs, 1);
  esp_rom_delay_us(20);

  // 2. Rails off and held.
  safetyLlHoldRails(reason, cut5v);
}

// Rails off, then held low by the RTC IO mux (survives a core reset).
void IRAM_ATTR safetyLlHoldRails(uint16_t reason, bool cut5v) {
  uint8_t en[3] = {pins.en36, pins.en12, pins.en5};
  for (int i = 0; i < (cut5v ? 3 : 2); i++) {
    pinOut(en[i], 0);
    REG_WRITE(RTC_GPIO_OUT_W1TC_REG, BIT(OUT_S + en[i]));
    SET_PERI_REG_MASK(PAD_REG(en[i]), BIT(MUX_BIT));
  }
  if (reason) DATA[D_TRIP] = reason;
}

void esp_task_wdt_isr_user_handler(void);
void IRAM_ATTR esp_task_wdt_isr_user_handler(void) {
  if (armed) safetyLlCutNow(SAFETY_TRIP_WATCHDOG, true);
}

void safetyLlArmIsr(bool on) {
  armed = on;
}

void safetyLlRelease(void) {
  const uint8_t n[6] = {pins.en36, pins.en12, pins.en5,
                        pins.cs,   pins.mosi, pins.sck};
  for (int i = 0; i < 6; i++)
    CLEAR_PERI_REG_MASK(PAD_REG(n[i]), BIT(MUX_BIT));
}

// ---- RTC watchdog (RWDT): resets the chip, RTC included ----
// The RTC slow clock is the internal ~136 kHz RC oscillator, so the time
// is approximate.
static wdt_hal_context_t rwdt = RWDT_HAL_CONTEXT_DEFAULT();

void safetyLlRwdtStart(uint32_t ms) {
  wdt_hal_write_protect_disable(&rwdt);
  wdt_hal_config_stage(&rwdt, WDT_STAGE0, ms * 136, WDT_STAGE_ACTION_RESET_SYSTEM);
  wdt_hal_enable(&rwdt);
  wdt_hal_write_protect_enable(&rwdt);
}

void safetyLlRwdtFeed(void) {
  wdt_hal_write_protect_disable(&rwdt);
  wdt_hal_feed(&rwdt);
  wdt_hal_write_protect_enable(&rwdt);
}

void safetyLlRwdtStop(void) {
  wdt_hal_write_protect_disable(&rwdt);
  wdt_hal_disable(&rwdt);
  wdt_hal_write_protect_enable(&rwdt);
}
