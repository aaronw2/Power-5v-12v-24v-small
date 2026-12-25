// PowerBoardApp - watchdogs and the ULP safety monitor (see safety.h)
#include "safety.h"
#include "safety_ll.h"
#include <driver/rtc_io.h>
#include <esp_system.h>
#include <esp_task_wdt.h>

// The ULP and the interrupt reach these pins through the RTC IO mux, and the
// interrupt writes GPIO_OUT directly: all must be RTC GPIOs below 22.
static_assert(GPIO_5V_EN < 22 && GPIO_12V_EN < 22 && GPIO_36V_EN < 22 &&
                  SS < 22 && MOSI < 22 && SCK < 22 && GPIO_TEMP_ALERT < 22,
              "safety pins must be RTC GPIOs (0..21)");

static esp_reset_reason_t resetReason;
static uint16_t bootTrip;
static bool ulpOk;
static uint32_t lastFeed;
static TaskHandle_t loopTask;  // the only task that may feed the watchdogs

void safetyEarly() {
  safetyLlStop();  // a ULP left running would fight the start-up
  resetReason = esp_reset_reason();
  // RTC memory is random after power-on; after any other reset it holds
  // what the ULP or the watchdog interrupt wrote.
  bootTrip = (resetReason != ESP_RST_POWERON && safetyLlDataValid())
                 ? safetyLlTrip()
                 : (uint16_t)SAFETY_TRIP_NONE;
}

static void onRestart() {
  // Clean restart (reboot command, firmware update): everything off and
  // held through the reset, the ULP stopped so it doesn't report a trip.
  safetyLlArmIsr(false);
  safetyLlStop();
  safetyLlCutNow(SAFETY_TRIP_NONE, false);
}

void safetyBegin() {
  loopTask = xTaskGetCurrentTaskHandle();  // setup() runs in the loop task
  // boardBegin() has set the digital levels (rails off, chain idle):
  // give the pads back if a trip left them on the RTC mux.
  safetyLlRelease();

  safety_pins_t p = {};
  p.en5 = GPIO_5V_EN;
  p.en12 = GPIO_12V_EN;
  p.en36 = GPIO_36V_EN;
  p.cs = SS;
  p.mosi = MOSI;
  p.sck = SCK;
  p.alert = GPIO_TEMP_ALERT;
  p.drvDevices = 2;
  ulpOk = safetyLlStart(&p, SAFETY_ULP_MS,
                        SAFETY_HEARTBEAT_MS / SAFETY_ULP_MS,
                        SAFETY_HOT_READINGS);

  esp_task_wdt_config_t cfg = {};
  cfg.timeout_ms = SAFETY_WDT_MS;
  cfg.idle_core_mask = 1 << 0;  // as the core's default
  cfg.trigger_panic = true;
  esp_task_wdt_reconfigure(&cfg);
  enableLoopWDT();  // the core feeds it after every loop()
  safetyLlArmIsr(true);

  safetyLlRwdtStart(SAFETY_RWDT_MS);
  esp_register_shutdown_handler(onRestart);
  // The rest of setup() (driver clear, Wi-Fi) runs before the first
  // heartbeat: allow it.
  safetyGraceMs(10000);
}

void safetyLoop() {
  safetyLlHeartbeat();
  uint32_t now = millis();
  if (now - lastFeed >= 500) {
    lastFeed = now;
    safetyLlRwdtFeed();
  }
}

void safetyFeedAll() {
  // Only the loop task's progress counts: the web task must never keep the
  // safety monitor quiet while loop() is stuck.
  if (xTaskGetCurrentTaskHandle() != loopTask) return;
  safetyLlHeartbeat();
  esp_task_wdt_reset();
  safetyLlRwdtFeed();
  lastFeed = millis();
}

void safetyGraceMs(uint32_t ms) {
  safetyLlGrace((ms + SAFETY_ULP_MS - 1) / SAFETY_ULP_MS);
}

uint16_t safetyTrip() {
  return safetyLlTrip();
}

const char *safetyTripName(uint16_t t) {
  switch (t) {
    case SAFETY_TRIP_NONE:
      return "none";
    case SAFETY_TRIP_HEARTBEAT:
      return "safety monitor: program stopped";
    case SAFETY_TRIP_TEMP:
      return "safety monitor: board over the shutdown temperature";
    case SAFETY_TRIP_WATCHDOG:
      return "task watchdog: program stopped";
    case SAFETY_TRIP_MANUAL:
      return "emergency stop";
    default:
      return "unknown";
  }
}

void safetyClear() {
  safetyLlClearTrip();
  safetyLlRelease();
}

void safetyDriversPowered(bool on) {
  safetyLlDriversPowered(on);
}

void safetyEmergencyStop() {
  // The caller has switched the outputs off through SPI; the SPI pins stay
  // with the SPI peripheral so the board works again after a clear.
  safetyLlHoldRails(SAFETY_TRIP_MANUAL, false);
}

const char *safetyResetReason() {
  switch (resetReason) {
    case ESP_RST_POWERON:
      return "power-on";
    case ESP_RST_EXT:
      return "reset pin";
    case ESP_RST_SW:
      return "restart";
    case ESP_RST_PANIC:
      return "crash or task watchdog";
    case ESP_RST_INT_WDT:
      return "interrupt watchdog";
    case ESP_RST_TASK_WDT:
      return "task watchdog";
    case ESP_RST_WDT:
      return "RTC watchdog";
    case ESP_RST_BROWNOUT:
      return "brown-out (supply dipped)";
    case ESP_RST_USB:
      return "USB";
    case ESP_RST_JTAG:
      return "JTAG";
    case ESP_RST_DEEPSLEEP:
      return "deep sleep";
    default:
      return "unknown";
  }
}

uint16_t safetyBootTrip() {
  return bootTrip;
}

bool safetyBootUnclean() {
  switch (resetReason) {
    case ESP_RST_PANIC:
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
    case ESP_RST_BROWNOUT:
      return true;
    default:
      return bootTrip != SAFETY_TRIP_NONE;
  }
}

bool safetyUlpRunning() {
  return ulpOk && safetyLlRunning();
}

void safetyJson(JsonObject o) {
  o["resetReason"] = safetyResetReason();
  o["bootTrip"] = bootTrip ? safetyTripName(bootTrip) : "";
  o["ulpMonitor"] = safetyUlpRunning();
  o["ulpProgramWords"] = safetyLlProgramWords();
  o["trip"] = safetyTrip() ? safetyTripName(safetyTrip()) : "";
  o["missedHeartbeats"] = safetyLlMisses();
  o["taskWatchdogMs"] = SAFETY_WDT_MS;
  o["heartbeatLimitMs"] = SAFETY_HEARTBEAT_MS;
  o["rtcWatchdogMs"] = SAFETY_RWDT_MS;
  o["tempAlert"] = rtc_gpio_get_level((gpio_num_t)GPIO_TEMP_ALERT) == 0;
}

String safetyText() {
  String s = String("Last reset: ") + safetyResetReason();
  if (bootTrip) s += String(" (") + safetyTripName(bootTrip) + ")";
  s += String("\nULP safety monitor: ") +
       (safetyUlpRunning() ? "running" : "NOT RUNNING") + ", " +
       safetyLlProgramWords() + " of 112 words, trips after " +
       SAFETY_HEARTBEAT_MS + " ms without a heartbeat or " +
       SAFETY_HOT_READINGS + " TMP102 alerts in a row\n";
  s += String("Task watchdog: ") + SAFETY_WDT_MS + " ms; RTC watchdog: about " +
       SAFETY_RWDT_MS + " ms\n";
  if (safetyTrip()) s += String("TRIPPED: ") + safetyTripName(safetyTrip()) + "\n";
  return s;
}
