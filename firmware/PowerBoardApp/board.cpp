// PowerBoardApp - hardware layer. Register maps: INA3221 TI SBOS576C 7.6,
// TMP102 TI SBOS397I 6.5; the other chips have their own libraries.
#include "board.h"
#include "config.h"
#include "safety.h"
#include <SPI.h>
#include <TPS55289.h>
#include <Wire.h>
#include <driver/rtc_io.h>
#include <driver/temperature_sensor.h>
#include <soc/spi_struct.h>

const char *const RAIL_NAMES[RAIL_COUNT] = {"5v", "12v", "36v"};

static_assert(RAIL_12V_LIMIT_MA * R313_MOHM >= 500 &&
                  RAIL_12V_LIMIT_MA * R313_MOHM <= 63500,
              "RAIL_12V_LIMIT_MA is out of range for R313");

CYPD3177 pd;
LM51261A boost;
DRV81646 drv;
PwmFan blower;
static TPS55289 buck;

static bool railOn[RAIL_COUNT];
static uint32_t railSince[RAIL_COUNT];
static uint32_t vm1Mv, vm1At;  // last +12V reading (INA3221 channel 1)
static uint32_t buckMv = RAIL_12V_DEFAULT_MV;
static uint8_t boostV = RAIL_36V_DEFAULT_V;
static bool pdOk;
static void (*pdEventFn)(const char *);

// ---- Fault interrupts --------------------------------------------------------------
// Every fault pin wakes the loop task at once (boardWaitEvent()); the loop
// then reads the chips over I2C/SPI, which an interrupt can't do.
static TaskHandle_t wakeTask;
static volatile bool pinEvent;

static void IRAM_ATTR wakeLoop(void *) {
  if (!wakeTask) return;
  BaseType_t woken = pdFALSE;
  vTaskNotifyGiveFromISR(wakeTask, &woken);
  portYIELD_FROM_ISR(woken);
}

static void IRAM_ATTR pinIsr(void *arg) {
  pinEvent = true;
  wakeLoop(arg);
}

void boardWaitEvent(uint32_t ms) {
  ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(ms));
}

// ---- Setup ------------------------------------------------------------------------
void boardBegin() {
  wakeTask = xTaskGetCurrentTaskHandle();  // setup() runs in the loop task
  // Rails first: 5 V on (status LED, eyes, J601), 12 V and 36 V off.
  pinMode(GPIO_5V_EN, OUTPUT);
  digitalWrite(GPIO_5V_EN, HIGH);
  railOn[RAIL_5V] = true;
  railSince[RAIL_5V] = millis();
  pinMode(GPIO_12V_EN, OUTPUT);
  digitalWrite(GPIO_12V_EN, LOW);
  digitalWrite(GPIO_36V_EN, LOW);  // boost.begin() keeps this level
  pinMode(GPIO_36V_EN, OUTPUT);
  pinMode(GPIO_5V_GOOD, INPUT);  // external pull-ups to 3V3
  pinMode(GPIO_36V_OK, INPUT);
  // GPIO21 = PG_12, the TPS55289's open-drain FB/INT, pulled up by R301
  // (100k to the chip's VCC) with R302 (121k) to GND: about 2.85 V high,
  // above the ESP32's 2.48 V. No internal pull-up: FB/INT may not go more
  // than 0.3 V above VCC (TPS55289-Q1 abs. max.), and VCC is 0 V while
  // EN_12V is low. With 12 V off the pin reads low, so it is read and its
  // interrupt armed only while 12 V is on (railSet()).
  pinMode(GPIO_12V_GOOD, INPUT);
  pinMode(GPIO_PWR_SW_FAULT, INPUT);
  pinMode(GPIO_USBC_PWR, INPUT);
  pinMode(GPIO_TEMP_ALERT, INPUT);
  pinMode(GPIO_BOOT_BTN, INPUT_PULLUP);
  static const uint8_t buttons[] = BUTTON_PINS;  // J205: no pull-ups on the board
  for (uint8_t b : buttons) pinMode(b, INPUT_PULLUP);

  // DRV81646 chain on the FSPI pins (GPIO10-13), hardware SPI mode 1 at
  // 1 MHz (MISO has a 2.2 kOhm pull-up). The library drives nSCS itself,
  // because it is held low across both chips and SPISTAT is read before the
  // first clock.
  pinMode(SS, OUTPUT);
  digitalWrite(SS, HIGH);
  SPI.begin(SCK, MISO, MOSI, -1);
  // MOSI must idle high: before the first clock the DRV81646 puts SPISTAT =
  // SDI AND NOT(error) on SDO. SPI.begin() clears SPI_CTRL_REG, and on the
  // S3 that makes MOSI idle low (d_pol = 0), so SPISTAT would always read 0.
  // SPI is FSPI = GPSPI2 on the S3.
  GPSPI2.ctrl.d_pol = 1;
  GPSPI2.cmd.update = 1;  // copy the setting into the SPI clock domain
  while (GPSPI2.cmd.update) {
  }
  drv.begin(SS, 2, SPI, 1000000, MISO, GPIO_PWR_SW_FAULT);
  drv.enableFaultInterrupt();

  Wire.begin(SDA, SCL, 100000);
  buck.begin(Wire, I2C_ADDR_TPS55289, GPIO_12V_EN, GPIO_12V_GOOD);
  buck.disableFaultInterrupt();  // armed while 12 V is on (railSet())
  boost.begin(Wire, LM51261A::DEFAULT_ADDRESS, GPIO_36V_EN, GPIO_36V_OK);
  // Fault pins: each interrupt sets its driver's flag and wakes loop(),
  // which checks at once instead of at the next 100 ms pass.
  drv.onFault(wakeLoop);         // GPIO16: DRV81646 nFAULT + INA3221 alerts
  buck.onFault(wakeLoop);        // GPIO21: TPS55289 FB/INT, while 12 V is on
  boost.enableFaultInterrupt();  // GPIO17: LM51261A nFAULT
  boost.onFault(wakeLoop);
  attachInterruptArg(digitalPinToInterrupt(GPIO_5V_GOOD), pinIsr, nullptr,
                     FALLING);    // GPIO18: TPS552892 power good (5 V)
  pd.onInterrupt(wakeLoop);      // GPIO48: CYPD3177 HPI_INT (events)
  pdBegin();

  // Blower: until begin() the fan runs at full speed (Q601 off), which is
  // the safe default.
  blower.begin(GPIO_FAN_PWM, GPIO_FAN_TACH);

  // WS2812 chain: 10 MHz RMT clock, 0.1 us per tick.
  rmtInit(PIN_RGB_LED, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_2, 10000000);
}

// ---- Rails --------------------------------------------------------------------------
static bool buckStart() {
  // The range can only be set while the output is off.
  bool ok = buck.enable(true, 50, false) && buck.output(false) &&
            buck.setRange(TPS55289::RANGE_20V) && buck.setVoltage(buckMv) &&
            buck.setCurrentLimit(RAIL_12V_LIMIT_MA, R313_MOHM) &&
            buck.output(true);
  if (!ok) {
    buck.output(false);
    buck.enable(false);
  }
  return ok;
}

static bool boostApplyVoltage() {
  return boostV ? boost.setVoltage(boostV) : boost.useTrackingPin();
}

bool railSet(Rail r, bool on) {
  bool ok = true;
  if (r == RAIL_5V) {
    digitalWrite(GPIO_5V_EN, on ? HIGH : LOW);
  } else if (r == RAIL_12V) {
    if (on && !railOn[r]) {
      ok = buckStart();
      on = ok;
      if (ok) buck.enableFaultInterrupt();
    } else if (!on && railOn[r]) {
      // No more SPI: the ULP and the watchdog interrupt skip their frame.
      safetyDriversPowered(false);
      vm1At = 0;
      buck.disableFaultInterrupt();  // FB/INT floats to ~1.8 V when off
      buck.output(false);
      buck.enable(false);
    }
  } else {
    if (on && !railOn[r]) {
      ok = boost.enable(true, 20) && boostApplyVoltage();
      if (ok) boost.clearFaults();  // flags left from start-up
      else boost.enable(false);
      on = ok;
    } else if (!on && railOn[r]) {
      boost.enable(false);
    }
  }
  if (on && !railOn[r]) railSince[r] = millis();
  railOn[r] = on;
  return ok;
}

bool railIsOn(Rail r) {
  return railOn[r];
}
uint32_t railOnSinceMs(Rail r) {
  return railSince[r];
}

bool railPin(Rail r) {
  static const uint8_t pins[RAIL_COUNT] = {GPIO_5V_GOOD, GPIO_12V_GOOD,
                                           GPIO_36V_OK};
  return digitalRead(pins[r]) == HIGH;
}

bool rail12SetMv(uint32_t mv) {
  if (mv < RAIL_12V_MIN_MV || mv > RAIL_12V_MAX_MV) return false;
  buckMv = mv;
  return !railOn[RAIL_12V] || buck.setVoltage(mv);
}
uint32_t rail12Mv() {
  return buckMv;
}
int rail12Status() {
  return railOn[RAIL_12V] ? buck.status() : 0;
}

bool rail36SetV(uint8_t v) {
  if (v && (v < RAIL_36V_MIN_V || v > RAIL_36V_MAX_V)) return false;
  boostV = v;
  return !railOn[RAIL_36V] || boostApplyVoltage();
}
uint8_t rail36V() {
  return boostV;
}

// ---- INA3221 --------------------------------------------------------------------------
#define INA_CONFIG 0x00
#define INA_SHUNT(ch) (0x01 + 2 * (ch))  // 40 uV per step, bits 15..3
#define INA_BUS(ch) (0x02 + 2 * (ch))    // 8 mV per step, bits 15..3
#define INA_CRIT(ch) (0x07 + 2 * (ch))
#define INA_WARN(ch) (0x08 + 2 * (ch))
#define INA_MASK 0x0F
static const uint32_t MON_MOHM[MON_COUNT] = {R313_MOHM, R609_MOHM, R402_MOHM};

static bool inaWrite(uint8_t reg, uint16_t v) {
  Wire.beginTransmission((uint8_t)I2C_ADDR_INA3221);
  Wire.write(reg);
  Wire.write((uint8_t)(v >> 8));
  Wire.write((uint8_t)(v & 0xFF));
  return Wire.endTransmission() == 0;
}
static bool inaRead(uint8_t reg, uint16_t &v) {
  Wire.beginTransmission((uint8_t)I2C_ADDR_INA3221);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0 ||
      Wire.requestFrom((uint8_t)I2C_ADDR_INA3221, (uint8_t)2) != 2)
    return false;
  uint8_t hi = Wire.read();
  v = hi << 8 | (uint8_t)Wire.read();
  return true;
}
// mA x mOhm = uV; 40 uV per LSB, left-justified by 3 bits.
static uint16_t inaLimit(uint32_t ma, uint32_t mohm) {
  uint32_t lsb = ma * mohm / 40;
  return (lsb > 4095 ? 4095 : lsb) << 3;
}

bool monSetLimits(const uint32_t warnMa[MON_COUNT], const uint32_t critMa[MON_COUNT]) {
  bool ok = true;
  for (int ch = 0; ch < MON_COUNT; ch++)
    ok = ok && inaWrite(INA_CRIT(ch), inaLimit(critMa[ch], MON_MOHM[ch])) &&
         inaWrite(INA_WARN(ch), inaLimit(warnMa[ch], MON_MOHM[ch]));
  return ok;
}

bool monBegin(const uint32_t warnMa[MON_COUNT], const uint32_t critMa[MON_COUNT]) {
  bool ok = monSetLimits(warnMa, critMa);
  // Alert pins follow the current (no latch); the flags stay set until read.
  ok &= inaWrite(INA_MASK, 0x0000);
  // All three channels, average of 4, 1.1 ms conversions, continuous: each
  // channel every 6.6 ms, a new average every 26 ms.
  ok &= inaWrite(INA_CONFIG, 0x7327);
  monFlags();
  return ok;
}

bool monRead(MonCh ch, uint32_t &mv, int32_t &ma) {
  uint16_t shunt, bus;
  if (!inaRead(INA_SHUNT(ch), shunt) || !inaRead(INA_BUS(ch), bus))
    return false;
  int32_t uv = ((int16_t)shunt >> 3) * 40;
  int32_t v = ((int16_t)bus >> 3) * 8;
  mv = v < 0 ? 0 : v;
  ma = uv / (int32_t)MON_MOHM[ch];
  if (ch == MON_12V) {
    vm1Mv = mv;
    vm1At = millis() | 1;
    safetyDriversPowered(railOn[RAIL_12V] && mv >= DRV_VM_MIN_MV);
  }
  return true;
}

int monFlags() {
  uint16_t v;
  return inaRead(INA_MASK, v) ? v : -1;
}

// ---- TMP102 ----------------------------------------------------------------------------
static bool tmpWrite(uint8_t reg, int16_t v) {
  Wire.beginTransmission((uint8_t)I2C_ADDR_TMP102);
  Wire.write(reg);
  Wire.write((uint8_t)((uint16_t)v >> 8));
  Wire.write((uint8_t)(v & 0xFF));
  return Wire.endTransmission() == 0;
}

bool tempRead(float &celsius) {
  Wire.beginTransmission((uint8_t)I2C_ADDR_TMP102);
  Wire.write(0x00);  // temperature register
  if (Wire.endTransmission(false) != 0 ||
      Wire.requestFrom((uint8_t)I2C_ADDR_TMP102, (uint8_t)2) != 2)
    return false;
  uint8_t hi = Wire.read();  // two statements: the order of two reads in
  uint8_t lo = Wire.read();  // one expression is unspecified in C++
  int16_t raw = (int16_t)(hi << 8 | lo);
  celsius = (raw >> 4) * 0.0625f;  // 12-bit mode
  return true;
}

bool tempSetAlert(float highC, float lowC) {
  // Configuration (SBOS397I 6.5.3), written because an ESP32 reset doesn't
  // reset the TMP102 and other firmware may have changed it: 0x60A0 =
  // converting (SD = 0), comparator mode (TM = 0), ALERT active low
  // (POL = 0), one fault, 4 conversions/s, 12-bit. The ULP safety monitor
  // relies on this: ALERT low from highC until below lowC.
  // Limits: 12-bit, 0.0625 C per LSB, left-justified by 4 bits.
  return tmpWrite(0x01, 0x60A0) &&
         tmpWrite(0x03, (int16_t)(highC / 0.0625f) << 4) &&
         tmpWrite(0x02, (int16_t)(lowC / 0.0625f) << 4);
}

bool tempAlertActive() {
  // The ULP monitor reads this pin too, so it is on the RTC IO mux.
  return rtc_gpio_get_level((gpio_num_t)GPIO_TEMP_ALERT) == 0;
}

// ---- VEML7700 (light sensor board on J202) --------------------------------------------------
// Vishay VEML7700 datasheet, doc 84286 rev 1.8: 16-bit registers, low byte
// first (p.6); ALS_CONF_0 (0x00) is 0x0001 at power-up = shut down; 0x0800 =
// gain x2, 100 ms, no interrupt, on (p.7, table 1); 0.0336 lx per count at
// that setting, so 65535 = about 2200 lx (p.9); ID (0x07) = 0xC481 (p.9).
static const uint16_t VEML_CONF = 0x0800;
static const float VEML_LUX_PER_COUNT = 0.0336f;
static uint32_t vemlStartMs;  // set up at; the first result is 100 ms later

static bool vemlWrite(uint8_t reg, uint16_t v) {
  Wire.beginTransmission((uint8_t)I2C_ADDR_VEML7700);
  Wire.write(reg);
  Wire.write((uint8_t)(v & 0xFF));
  Wire.write((uint8_t)(v >> 8));
  return Wire.endTransmission() == 0;
}

static bool vemlRead(uint8_t reg, uint16_t &v) {
  Wire.beginTransmission((uint8_t)I2C_ADDR_VEML7700);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0 ||
      Wire.requestFrom((uint8_t)I2C_ADDR_VEML7700, (uint8_t)2) != 2)
    return false;
  uint8_t lo = Wire.read();
  uint8_t hi = Wire.read();
  v = hi << 8 | lo;
  return true;
}

static bool vemlSetUp() {
  vemlStartMs = millis();
  return vemlWrite(0x03, 0x0000) &&  // power saving mode off
         vemlWrite(0x00, VEML_CONF);
}

bool lightBegin() {
  uint16_t id;
  return vemlRead(0x07, id) && id == 0xC481 && vemlSetUp();
}

int lightRead(float &lux) {
  uint16_t conf, counts;
  if (!vemlRead(0x00, conf)) return -1;
  // Unplugged and plugged in again between two readings: it starts shut down.
  if (conf != VEML_CONF) return vemlSetUp() ? 0 : -1;
  if (millis() - vemlStartMs < 150) return 0;
  if (!vemlRead(0x04, counts)) return -1;
  lux = counts * VEML_LUX_PER_COUNT;
  return 1;
}

// ---- ESP32-S3 chip temperature ------------------------------------------------------------
// The ESP-IDF driver allows one owner: nothing else in this program calls
// the core's temperatureRead(), which would install its own (10-50 C).
bool chipTempRead(float &celsius) {
  static temperature_sensor_handle_t ts;
  static bool tried;
  if (!tried) {
    tried = true;  // one attempt: a failed install stays failed
    temperature_sensor_config_t cfg =
        TEMPERATURE_SENSOR_CONFIG_DEFAULT(CHIP_RANGE_MIN_C, CHIP_RANGE_MAX_C);
    if (temperature_sensor_install(&cfg, &ts) != ESP_OK) {
      ts = nullptr;
    } else if (temperature_sensor_enable(ts) != ESP_OK) {
      temperature_sensor_uninstall(ts);
      ts = nullptr;
    }
  }
  return ts && temperature_sensor_get_celsius(ts, &celsius) == ESP_OK;
}

// ---- DRV81646 ---------------------------------------------------------------------------
bool driversPowered() {
  if (!railOn[RAIL_12V]) return false;
  if (!vm1At || millis() - vm1At > 150) {
    uint32_t mv;
    int32_t ma;
    if (!monRead(MON_12V, mv, ma)) return false;
  }
  return vm1Mv >= DRV_VM_MIN_MV;
}

bool outputsWrite(uint8_t mask, DRV81646::Status *st) {
  if (!driversPowered()) {
    if (st) *st = DRV81646::Status();
    return false;
  }
  return drv.write(mask, st);
}
bool outputsRead(DRV81646::Status &st) {
  if (!driversPowered()) {
    st = DRV81646::Status();
    return false;
  }
  return drv.read(st);
}

bool faultsPending() {
  bool p = pinEvent || drv.faultPending() || buck.faultPending() ||
           boost.faultPending();
  pinEvent = false;
  drv.clearFaultPending();
  buck.clearFaultPending();
  boost.clearFaultPending();
  return p;
}

String boardClearDrivers() {
  // U502 runs from VM2, which sits at VBUS through the boost diode even with
  // the boost off, so its outputs can survive a reset. It only hears SPI
  // through U501, which needs the 12 V rail: switch 12 V on, write all off,
  // switch it off again.
  // The chain is only clocked once +12V is measured (driversPowered()).
  if (!railSet(RAIL_12V, true)) return "12 V converter not answering";
  uint32_t t0 = millis();
  while (!driversPowered() && millis() - t0 < DRV_POWER_TIMEOUT_MS) delay(5);
  if (!driversPowered()) {
    uint32_t mv = vm1Mv;
    railSet(RAIL_12V, false);
    return "12 V didn't come up (" + String(mv / 1000.0f, 1) +
           " V): output drivers not cleared";
  }
  DRV81646::Status st;
  bool sent = drv.write(0, &st) && st.ok && !st.noResponse;
  railSet(RAIL_12V, false);
  if (!sent) return "output drivers (DRV81646) not answering";
  // The read after the write reports SPISTAT for the write: 0 = a chip
  // rejected the "all off" frame. SLVSI23A 6.4.3.1 gives two different
  // parity results (its formula and EVM code: 0x9E for its example; its
  // worked example: 0x9C). The library, the watchdog interrupt and the ULP
  // use the formula ("all off" = 0x09); this is where a wrong guess shows.
  if (!st.spiStat)
    return "output drivers rejected the \"all off\" frame (SPI parity): "
           "the emergency power cut can't switch them off";
  return "";
}

// ---- USB-PD --------------------------------------------------------------------------------
static void pdEvent(const Event &e) {
  if (pdEventFn && e.async) pdEventFn(responseName(e.code));
}

bool pdBegin() {
  if (pdOk) return pd.isConnected();
  // The interrupt only sets a flag; pdPoll() reads the events.
  pdOk = pd.begin(Wire, I2C_ADDR_CYPD3177, GPIO_PD_INT);
  if (pdOk) pd.onEvent(pdEvent);
  return pdOk;
}
bool pdReady() {
  return pdOk;
}
void pdPoll() {
  if (pdOk) pd.poll();  // returns at once when HPI_INT is high
}
bool pdSwitchOn() {
  return digitalRead(GPIO_USBC_PWR) == LOW;
}
void pdOnEvent(void (*fn)(const char *)) {
  pdEventFn = fn;
}

// ---- WS2812 chain ------------------------------------------------------------------------
// WS2812C-2020: T0H 0.3 us / T1H 0.75 us, about 1.25 us per bit, GRB order.
// At 0.1 us per tick: 0 = 4 high + 8 low, 1 = 8 high + 4 low.
void ledsShow(const uint32_t *rgb, int n) {
  static rmt_data_t sym[LED_MAX * 24];
  if (n > LED_MAX) n = LED_MAX;
  int k = 0;
  for (int i = 0; i < n; i++) {
    uint32_t c = rgb[i];
    uint32_t grb = ((c >> 8) & 0xFF) << 16 | ((c >> 16) & 0xFF) << 8 |
                   (c & 0xFF);
    for (int b = 23; b >= 0; b--) {
      bool one = grb >> b & 1;
      sym[k].level0 = 1;
      sym[k].duration0 = one ? 8 : 4;
      sym[k].level1 = 0;
      sym[k].duration1 = one ? 4 : 8;
      k++;
    }
  }
  // The line idles low between frames, which latches the colours.
  if (k) rmtWrite(PIN_RGB_LED, sym, k, 50);
}

// ---- Misc ---------------------------------------------------------------------------------------
bool bootButtonDown() {
  return digitalRead(GPIO_BOOT_BTN) == LOW;
}

bool buttonDown(int button) {
  static const uint8_t pins[] = BUTTON_PINS;
  if (button < 1 || button > (int)sizeof pins) return false;
  return digitalRead(pins[button - 1]) == LOW;
}
