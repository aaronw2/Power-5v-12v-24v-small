// PowerBoardTest - test sequence
#include "tests.h"
#include "hw.h"
#include "config.h"
#include "power.h"
#include <WiFi.h>
#include <stdarg.h>

// ---- Logging ----------------------------------------------------------------
static String logRing[40];
static int logHead = 0;
static portMUX_TYPE logMux = portMUX_INITIALIZER_UNLOCKED;

void logf(const char *fmt, ...) {
  char buf[256];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  Serial.println(buf);
  char line[272];
  snprintf(line, sizeof(line), "%7.1f %s", millis() / 1000.0f, buf);
  portENTER_CRITICAL(&logMux);
  logRing[logHead] = line;
  logHead = (logHead + 1) % 40;
  portEXIT_CRITICAL(&logMux);
}

String logText() {
  String s;
  for (int i = 0; i < 40; i++) {
    const String &l = logRing[(logHead + i) % 40];
    if (l.length()) {
      s += l;
      s += '\n';
    }
  }
  return s;
}

static String prompt;
const String &testsPrompt() {
  return prompt;
}

// ---- Helpers ----------------------------------------------------------------
static String hex2(uint8_t v) {
  char b[5];
  snprintf(b, sizeof b, "0x%02X", v);
  return b;
}

static bool ensureRail(Rail r, uint32_t timeoutMs, String &msg) {
  if (!railEnabled(r)) railSet(r, true);
  if (!railWait(r, true, timeoutMs)) {
    msg += String(RAILS[r].name) + " rail did not report good. ";
    return false;
  }
  return true;
}

// Motor supplies: VM1 = +12V, VM2 = +36V with the default JP501/JP502 settings.
static bool motorSuppliesOn(String &msg) {
  buckSetMv(RAIL_12V_MV);
  bool ok = ensureRail(RAIL_12V, RAIL_12V_ON_MS, msg);
  ok &= ensureRail(RAIL_36V, RAIL_36V_ON_MS, msg);
  delay(20);
  powerFaults();  // clear flags from the start-up currents
  return ok;
}

// ---- Tests ------------------------------------------------------------------
static bool tMcu(String &msg) {
  uint32_t psram = ESP.getPsramSize(), flash = ESP.getFlashChipSize();
  msg = String(ESP.getChipModel()) + " rev " + ESP.getChipRevision() +
        ", flash " + flash / 1048576 + " MB, PSRAM " + psram / 1048576.0f +
        " MB, MAC " + WiFi.macAddress();
  bool ok = flash >= 16u * 1048576 && psram >= 7u * 1048576;
  if (!ok) msg += " - expected 16 MB flash and 8 MB PSRAM (N16R8)";
  return ok;
}

static bool tI2c(String &msg) {
  uint8_t found[16];
  int n = i2cScan(found, 16);
  msg = "found:";
  bool havePd = false, tmp = false, mon = false;
  for (int i = 0; i < n; i++) {
    msg += " " + hex2(found[i]);
    havePd |= found[i] == I2C_ADDR_CYPD3177;
    tmp |= found[i] == I2C_ADDR_TMP102;
    mon |= found[i] == I2C_ADDR_INA3221;
  }
  if (!n) msg += " nothing";
  if (!havePd) msg += "; CYPD3177 (0x08) missing";
  if (!tmp) msg += "; TMP102 (0x48) missing";
  if (!mon) msg += "; INA3221 (0x40) missing";
  return havePd && tmp && mon;
}

static bool tTemp(String &msg) {
  float c;
  if (!tmp102Read(c)) {
    msg = "TMP102 read failed";
    return false;
  }
  bool alert = digitalRead(GPIO_TEMP_ALERT) == LOW;
  msg = String(c, 2) + " C, ALERT " + (alert ? "active" : "inactive");
  bool ok = c >= TEMP_MIN_C && c <= TEMP_MAX_C && !alert;
  if (c < TEMP_MIN_C || c > TEMP_MAX_C)
    msg += " - outside " + String(TEMP_MIN_C, 0) + ".." +
           String(TEMP_MAX_C, 0) + " C";
  return ok;
}

static bool tUsbPd(String &msg) {
  if (!pdStart()) {
    msg = "CYPD3177 did not answer on HPI";
    return false;
  }
  Contract c;
  Pdo caps[CYPD3177::MAX_PDOS];
  uint8_t mode;
  bool haveContract;
  int n;
  {
    I2CGuard g;
    mode = pd.deviceMode();
    haveContract = pd.contract(c);
    // Cached list only: Get_Source_Cap makes the CYPD3177 renegotiate and
    // switched VBUS (feeding the rails) may blink. "pd caps" asks for it.
    n = pd.cachedSourceCapabilities(caps, CYPD3177::MAX_PDOS);
  }
  bool sw = pdSwitchOn();
  msg = "DEVICE_MODE " + hex2(mode) + ", VBUS " +
        String(c.vbusMv / 1000.0f, 1) + " V";
  if (!haveContract)
    msg += ", contract read failed";
  else if (c.pd)
    msg += ", PD contract " + String(c.mv / 1000.0f, 1) + " V / " +
           String(c.ma / 1000.0f, 2) + " A (" + c.pdo.toString() + ")";
  else if (c.attached)
    msg += ", no PD contract, Type-C " + String(c.rpCurrentMa) + " mA";
  else
    msg += ", no source attached";
  msg += ", VBUS switch " + String(sw ? "on" : "OFF");
  if (n) {
    msg += ", source offers " + String(n) + " PDOs, max " +
           String(pd.maxSourceVoltageMv() / 1000.0f, 1) + " V / " +
           String(pd.maxSourcePowerMw() / 1000.0f, 0) + " W";
    for (int i = 0; i < n; i++)
      logf("  source PDO %d: %s", i + 1, caps[i].toString().c_str());
  }
  return haveContract && c.vbusMv >= VBUS_MIN_MV && sw;
}

static bool railCycle(Rail r, uint32_t onMs, String &msg,
                      bool offCheckIsFatal) {
  // off -> on -> off, timing PG
  railSet(r, false);
  delay(50);
  uint32_t t0 = millis();
  railSet(r, true);
  bool on = railWait(r, true, onMs);
  uint32_t tOn = millis() - t0;
  msg =
      String(RAILS[r].name) + (on ? " good after " + String(tOn) + " ms"
                                  : " NOT good after " + String(onMs) + " ms");
  if (r == RAIL_5V) ledRefresh();
  delay(200);
  bool stillOn = railGood(r);
  if (on && !stillOn) msg += ", dropped out";
  msg += ", " + monText(r == RAIL_12V ? MON_12V : MON_5V);
  railSet(r, false);
  bool off = railWait(r, false, RAIL_OFF_MS);
  msg += off ? ", PG low after disable" : ", PG still high after disable";
  if (r == RAIL_5V) {
    railSet(r, true);
    railWait(r, true, onMs);
  }
  return on && stillOn && (off || !offCheckIsFatal);
}

static bool tRail5(String &msg) {
  return railCycle(RAIL_5V, RAIL_5V_ON_MS, msg, false);
}
static bool tRail12(String &msg) {
  buckSetMv(RAIL_12V_MV);
  if (!railCycle(RAIL_12V, RAIL_12V_ON_MS, msg, false)) return false;
  // Once more, now without the start-up current: no limit may trip.
  railSet(RAIL_12V, true);
  bool ok = railWait(RAIL_12V, true, RAIL_12V_ON_MS);
  delay(100);
  powerFaults();
  delay(100);
  String f = powerFaults();
  railSet(RAIL_12V, false);
  msg += f.length() ? ", faults: " + f : String(", no faults");
  return ok && !f.length();
}

static bool tRail36(String &msg) {
  railSet(RAIL_36V, false);
  delay(50);
  uint32_t t0 = millis();
  railSet(RAIL_36V, true);
  bool on = railWait(RAIL_36V, true, RAIL_36V_ON_MS);
  msg = on ? "nFAULT high after " + String(millis() - t0) + " ms"
           : "nFAULT still low after " + String(RAIL_36V_ON_MS) + " ms";
  bool ok = on;
  LM51261A::Registers r;
  bool rd;
  int status = -1;
  LM51261A::State state = LM51261A::STATE_UNKNOWN;
  {
    I2CGuard g;
    rd = boost.readAll(r);
    if (rd) boost.clearFaults();  // flags latched during soft start
  }
  delay(20);
  {
    I2CGuard g;
    status = boost.status();
    state = boost.state();
  }
  if (rd && status >= 0) {
    msg += ", LM51261A VOUT reg " + hex2(r.vout) +
           (r.vout >= 0x37 ? " (ATRK pin)" : " (" + String(6 + r.vout) + " V)");
    msg += ", state " + String(LM51261A::stateName(state));
    msg += ", status " + LM51261A::statusString(status);
    if (state != LM51261A::ACTIVE_DEM && state != LM51261A::ACTIVE_FPWM &&
        state != LM51261A::BYPASS) {
      msg += " - not switching";
      ok = false;
    }
    if (status & ~LM51261A::ST_TSD_WARN) {
      msg += " - fault flags set";
      ok = false;
    }
  } else {
    msg += ", LM51261A did not answer at 0x60";
    ok = false;
  }
  // U302 channel 3: the converter's input from VBUS across R402, unloaded.
  // Switching losses alone: a little current, and never negative (a
  // negative reading means IN+3 and IN-3 are swapped).
  uint32_t inMv;
  int32_t inMa;
  if (monRead(MON_36IN, inMv, inMa)) {
    msg += ", input " + String(inMa / 1000.0f, 3) + " A from " +
           String(inMv / 1000.0f, 1) + " V";
    if (inMv < 4500) {
      msg += " - VBUS reads low (channel 3 not connected?)";
      ok = false;
    }
    if (inMa < -12) {
      msg += " - negative: IN+3 and IN-3 swapped?";
      ok = false;
    } else if (inMa > RAIL_36V_IDLE_MA) {
      msg += " - too much with nothing connected";
      ok = false;
    }
  } else {
    msg += ", INA3221 not answering";
    ok = false;
  }
  railSet(RAIL_36V, false);
  bool off = railWait(RAIL_36V, false, RAIL_OFF_MS);
  msg +=
      off ? ", nFAULT low after disable" : ", nFAULT still high after disable";
  return ok && off;
}

static bool tDrvSpi(String &msg) {
  bool ok = motorSuppliesOn(msg);
  if (!driversPowered()) {
    msg += " - +12V not up: the chain has no supply, nothing sent";
    return false;
  }
  DRV81646::Status st;
  drv.allOff();
  drv.read(st);
  drv.read(st);
  msg += "idle response U501 " + hex2(st.raw[0]) + " U502 " + hex2(st.raw[1]) +
         ", SPISTAT " + st.spiStat;
  if (st.noResponse) {
    msg += " - no data from chain (check VM1/VM2, SPI mode resistors)";
    ok = false;
  } else if (st.state || st.fault) {
    msg += " - outputs/faults not clear";
    ok = false;
  }
  if (!st.spiStat) {
    msg += " - SPISTAT reported an error";
    ok = false;
  }
  // A bad-parity frame must be rejected and reported by SPISTAT on the next
  // frame.
  bool detected = drv.testParityDetection();
  msg += detected ? ", parity error detected" : ", parity error NOT detected";
  ok &= detected;
  if (drv.faultPinActive()) {
    msg += ", ~PWR_SW_FAULT active " + powerFaults();
    ok = false;
  }
  return ok;
}

static bool tMotors(String &msg) {
  bool ok = motorSuppliesOn(msg);
  if (!driversPowered()) {
    msg += " - +12V not up: the chain has no supply, nothing sent";
    return false;
  }
  delay(5);
  drv.clearFaultPending();  // nFAULT is low briefly while VM comes up
  for (int ch = 0; ch < drv.channels(); ch++) {
    DRV81646::Status st;
    // On alone for MOTOR_PULSE_MS: reads on, no fault, nFAULT high; then
    // all off and reads off.
    bool chOk = drv.checkChannel(ch, MOTOR_PULSE_MS, &st);
    bool glitch = drv.faultPending();  // nFAULT pulsed low at some point
    drv.clearFaultPending();
    chOk &= !glitch;
    logf("  J%d: state %s fault %s SPISTAT %d nFAULT %s -> %s", 501 + ch,
         hex2(st.state).c_str(), hex2(st.fault).c_str(), st.spiStat,
         glitch ? "went LOW" : "high", chOk ? "ok" : "FAIL");
    String f = powerFaults();  // U302 shares the fault line
    if (f.length()) logf("  J%d: %s", 501 + ch, f.c_str());
    chOk &= !f.length();
    msg += "J" + String(501 + ch) + (chOk ? " ok  " : " FAIL  ");
    ok &= chOk;
  }
  return ok;
}

static bool tJ204(String &msg) {
  if (!railGood(RAIL_5V)) {
    msg = "5V rail not good";
    return false;
  }
  prompt = "Watch J204 pins 2-5 (5V outputs): walking 1, three passes";
  logf("  %s", prompt.c_str());
  for (int pass = 0; pass < 3; pass++)
    for (int i = 0; i < 4; i++) {
      for (int j = 0; j < 4; j++) j204Write(j, j == i);
      delay(J204_STEP_MS);
    }
  for (int j = 0; j < 4; j++) j204Write(j, false);
  prompt = "";
  msg = "walking 1 sent on IO41, IO42, IO39, IO40 - confirm with scope/LEDs";
  return true;
}

static bool waitPress(bool (*down)(int), int arg, uint32_t color,
                      const String &what, String &msg) {
  prompt = "Press " + what;
  logf("  %s (%d s)", prompt.c_str(), BUTTON_TIMEOUT_MS / 1000);
  uint32_t t0 = millis();
  while (millis() - t0 < BUTTON_TIMEOUT_MS) {
    if (down(arg)) {
      delay(BUTTON_DEBOUNCE_MS);
      if (down(arg)) {
        ledSet(0xFFFFFF);
        logf("  %s pressed", what.c_str());
        while (down(arg) && millis() - t0 < BUTTON_TIMEOUT_MS) delay(5);
        delay(BUTTON_DEBOUNCE_MS);
        ledSet(color);
        return true;
      }
    }
    delay(5);
  }
  msg += what + " not pressed; ";
  return false;
}

static bool tButtons(String &msg) {
  const uint32_t color = 0xFFA000;
  String stuck;
  for (int i = 0; i < 4; i++)
    if (buttonDown(i)) stuck += " J205-" + String(i + 2);
  if (stuck.length()) {
    msg = "pressed before test:" + stuck;
    return false;
  }
  bool ok = true;
  for (int i = 0; i < 4; i++) {
    ok &= waitPress(
        buttonDown, i, color,
        "button on J205 pin " + String(i + 2) + " (GPIO" + BUTTON_PINS[i] + ")",
        msg);
    // the other inputs must not have changed
  }
  ok &= waitPress([](int) { return bootDown(); }, 0, color,
                  "BOOT button (SW202)", msg);
  prompt = "";
  if (ok) msg = "J205 pins 2-5 and BOOT detected";
  return ok;
}

static bool tWifi(String &msg) {
  if (WiFi.status() == WL_CONNECTED) {
    msg = "connected to " + WiFi.SSID() + ", http://" +
          WiFi.localIP().toString() + "/ (" HOSTNAME ".local), RSSI " +
          WiFi.RSSI() + " dBm, OTA ready";
    return true;
  }
  if (WiFi.getMode() & WIFI_AP) {
    msg = "access point " + WiFi.softAPSSID() + ", http://" +
          WiFi.softAPIP().toString() + "/, OTA ready";
    return true;
  }
  msg = "no network";
  return false;
}

const TestDef TESTS[] = {
    {"mcu", "MCU, flash and PSRAM", 0xFFFFFF, false, tMcu},
    {"i2c", "I2C bus scan", 0x00FFFF, false, tI2c},
    {"temp", "TMP102 temperature", 0x0000FF, false, tTemp},
    {"usbpd", "USB-PD contract (CYPD3177)", 0xFF00FF, false, tUsbPd},
    {"5v", "5V rail (TPS552892)", 0xFFFF00, false, tRail5},
    {"12v", "12V rail (TPS55289)", 0xFF6000, false, tRail12},
    {"36v", "36V rail (LM51261A)", 0xFF0080, false, tRail36},
    {"drvspi", "DRV81646 SPI chain", 0x8000FF, false, tDrvSpi},
    {"motors", "Motor outputs J501-J508", 0x00A0A0, false, tMotors},
    {"j204", "J204 5V outputs", 0x0060FF, false, tJ204},
    {"buttons", "J205 buttons and BOOT", 0xFFA000, true, tButtons},
    {"wifi", "Wi-Fi and OTA", 0x60C0FF, false, tWifi},
};
const int TEST_COUNT = sizeof(TESTS) / sizeof(TESTS[0]);
TestResult results[sizeof(TESTS) / sizeof(TESTS[0])];

int testsFindId(const String &id) {
  for (int i = 0; i < TEST_COUNT; i++)
    if (id.equalsIgnoreCase(TESTS[i].id) || id.toInt() == i + 1) return i;
  return -1;
}

// ---- Runner -----------------------------------------------------------------
static volatile bool busy = false;
static volatile int current = -1;
static int runIndex;
static bool runInteractive, runStopOnFail;

bool testsBusy() {
  return busy;
}
int testsCurrent() {
  return current;
}

static bool runOne(int i) {
  const TestDef &t = TESTS[i];
  results[i].state = T_RUNNING;
  results[i].msg = "";
  current = i;
  ledSet(t.color);
  logf("[%d/%d] %s ...", i + 1, TEST_COUNT, t.name);
  uint32_t t0 = millis();
  String msg;
  bool ok = t.run(msg);
  results[i].ms = millis() - t0;
  results[i].msg = msg;
  results[i].state = ok ? T_PASS : T_FAIL;
  logf("[%d/%d] %s: %s - %s", i + 1, TEST_COUNT, t.name, ok ? "PASS" : "FAIL",
       msg.c_str());
  if (!ok) ledSet(LED_FAIL);
  return ok;
}

static void testTask(void *) {
  bool allOk = true;
  int first = runIndex < 0 ? 0 : runIndex,
      last = runIndex < 0 ? TEST_COUNT - 1 : runIndex;
  if (runIndex < 0)
    for (int i = 0; i < TEST_COUNT; i++) {
      results[i].state = T_NOT_RUN;
      results[i].msg = "";
    }
  for (int i = first; i <= last; i++) {
    if (TESTS[i].interactive && !runInteractive && runIndex < 0) {
      results[i].state = T_SKIPPED;
      results[i].msg = "skipped (quick run)";
      continue;
    }
    bool ok = runOne(i);
    allOk &= ok;
    if (!ok && runStopOnFail && runIndex < 0) {
      for (int j = i + 1; j < TEST_COUNT; j++) {
        results[j].state = T_SKIPPED;
        results[j].msg = "not run after failure";
      }
      break;
    }
  }
  prompt = "";
  safeState();
  ledSet(allOk ? LED_PASS : LED_FAIL);
  logf("=== %s: %s ===", runIndex < 0 ? "Test run" : TESTS[runIndex].name,
       allOk ? "ALL PASS" : "FAILED");
  current = -1;
  busy = false;
  vTaskDelete(nullptr);
}

bool testsStart(int index, bool includeInteractive, bool stopOnFail) {
  if (busy) return false;
  busy = true;
  runIndex = index;
  runInteractive = includeInteractive;
  runStopOnFail = stopOnFail;
  xTaskCreatePinnedToCore(testTask, "tests", 8192, nullptr, 1, nullptr, 1);
  return true;
}
