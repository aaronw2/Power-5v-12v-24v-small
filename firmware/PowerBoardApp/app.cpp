// PowerBoardApp - controller
#include "app.h"
#include "ble.h"
#include "config.h"
#include "firmware.h"
#include "problems.h"
#include "safety.h"
#include "script_lang.h"
#include "scripts.h"
#include "settings.h"
#include <TPS55289.h>
#include <math.h>
#include <stdarg.h>

#define FAN_MASK 0x0F    // J501-J504 on U501 (VM1, 12 V rail)
#define MOTOR_MASK 0xF0  // J505-J508 on U502 (VM2, 36 V rail)

static const char *const OUT_CONN[OUTPUT_COUNT] = {
    "J501", "J502", "J503", "J504", "J505", "J506", "J507", "J508"};

// ---- Lock -----------------------------------------------------------------------------
// loop() (protection, console) and the web task share everything here.
static SemaphoreHandle_t lockMtx;

AppLock::AppLock() {
  if (lockMtx) xSemaphoreTakeRecursive(lockMtx, portMAX_DELAY);
}
AppLock::~AppLock() {
  if (lockMtx) xSemaphoreGiveRecursive(lockMtx);
}

const char *levelName(Level l) {
  static const char *const n[] = {"ok", "warn", "fail", "short"};
  return n[l];
}

// ---- Measurements ------------------------------------------------------------------
static struct {
  bool tempOk;
  float tempC;
  bool chipOk, chipHot;  // ESP32-S3's own sensor; hot = warning, with hysteresis
  float chipC;
  bool monOk;
  uint32_t mv[MON_COUNT];
  int32_t ma[MON_COUNT];
  float avgMa[MON_COUNT];
  bool drvOk;
  uint8_t drvState;
  int buckStatus;
  int boostStatus;
  uint8_t boostState;
  uint32_t boostIlimMs, boostHotMs;  // last time these warnings were seen
  // USB-PD
  bool pdOk;
  Contract c;
  TypeCStatus tc;
  PdStatus ps;
  Pdo caps[CYPD3177::MAX_PDOS];
  int nCaps;
  // Light sensor board on J202 (optional, may come and go)
  bool lightFound;  // a VEML7700 answers
  bool lightOk;     // and lux holds a reading
  uint8_t lightMisses;
  float lux;
} M;

// ---- Outputs -----------------------------------------------------------------------------
static uint8_t outWant;     // the user wants these on
static uint8_t outCmd;      // written to the drivers
static uint8_t outLatched;  // switched off by a fault until faults are cleared
static uint8_t scriptOut;   // switched on by an expression: not saved
static uint32_t lastOnMs;
static bool drvResync;      // write the drivers again once VM1 is up

// ---- Health --------------------------------------------------------------------------------
struct Msg {
  Level lv;
  String text;
};
static Msg latched[8];
static int nLatched;
#define MAX_CURRENT 16  // conditions found by one evaluate()
static Msg current[MAX_CURRENT];
static int nCurrent;
static bool evaluated;  // first check done (LED dim white until then)
static bool otaActive;
static bool bootUnclean;  // watchdog, crash or trip before this boot
static uint16_t tripSeen;  // safety trip already handled

// 5 V overload: switched off, tried once more after a second.
static uint8_t fiveTrips;
static uint32_t fiveRetryAt, fiveTripMs;
static bool fiveHeldOff;

// USB-PD request from the web task, run by loop() (it takes seconds).
static bool pdQueued;
static uint32_t pdQueuedMv;
static bool pdQueuedSave;
static struct {
  bool any, pending, ok;
  uint32_t mv;
  String msg;
} pdLast;

// Boot: PD request, then outputs restored.
static uint8_t bootPhase;
static uint32_t bootMs;

// ---- Event log --------------------------------------------------------------------------------
struct LogEntry {
  uint32_t ms;
  char text[96];
};
static LogEntry logBuf[40];
static int logHead, logCount;
static void (*logSink)(const char *);

void appSetLogSink(void (*fn)(const char *)) {
  logSink = fn;
}

void appLog(const char *fmt, ...) {
  AppLock lock;  // also called from the web task
  LogEntry &e = logBuf[logHead];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(e.text, sizeof e.text, fmt, ap);
  va_end(ap);
  e.ms = millis();
  logHead = (logHead + 1) % 40;
  if (logCount < 40) logCount++;
  if (logSink) logSink(e.text);
}

static ProblemLevel pbLevel(Level lv) {
  return lv == LV_SHORT ? PB_SHORT : lv == LV_FAIL ? PB_FAIL : PB_WARN;
}

// A failure or short also stops every running expression: it switches off
// what it switched on. Every latched fault goes into the problem log.
static void latch(Level lv, const String &text) {
  for (int i = 0; i < nLatched; i++)
    if (latched[i].text == text) {
      if (lv > latched[i].lv) {
        latched[i].lv = lv;
        problemRecord(pbLevel(lv), text.c_str(), true);
        if (lv >= LV_FAIL) scriptsStopAll(text.c_str());
      }
      return;
    }
  if (nLatched < 8) latched[nLatched++] = {lv, text};
  appLog("%s: %s", lv == LV_SHORT ? "SHORT" : "FAULT", text.c_str());
  problemRecord(pbLevel(lv), text.c_str(), true);
  if (lv >= LV_FAIL) scriptsStopAll(text.c_str());
}

static void cur(Level lv, const String &text) {
  if (nCurrent < MAX_CURRENT) current[nCurrent++] = {lv, text};
}

Level appLevel() {
  Level l = LV_OK;
  for (int i = 0; i < nLatched; i++) l = max(l, latched[i].lv);
  for (int i = 0; i < nCurrent; i++) l = max(l, current[i].lv);
  return l;
}

static String amps(int32_t ma) {
  return String(ma / 1000.0f, 2) + " A";
}
static String volts(uint32_t mv) {
  return String(mv / 1000.0f, 2) + " V";
}

// ---- Rails and outputs --------------------------------------------------------------------------
static bool settled(Rail r, uint32_t ms) {
  return railIsOn(r) && millis() - railOnSinceMs(r) >= ms;
}
static bool rail12Ready() {
  return settled(RAIL_12V, RAIL_12V_SETTLE_MS);
}
static bool rail36Ready() {
  return settled(RAIL_36V, RAIL_36V_SETTLE_MS);
}
// The DRV81646 chain can be used: 12 V settled and +12V measured
// (outputsWrite() and outputsRead() refuse without it too).
static bool chainReady() {
  return rail12Ready() && driversPowered();
}

static void writeOutputs(uint8_t mask) {
  outCmd = mask;
  // A frame refused (no +12V) or lost: write everything again once the
  // chain answers.
  if (railIsOn(RAIL_12V) && !outputsWrite(outCmd)) drvResync = true;
}

// Switch the motor outputs off before VM1 goes: without U501, U502 can't be
// reached and would keep its outputs.
static void rail12Off() {
  bool motorsWereOn = outCmd & MOTOR_MASK;
  DRV81646::Status st;
  bool reached = outputsWrite(0, &st) && st.ok && !st.noResponse;
  outCmd = 0;
  railSet(RAIL_12V, false);
  if (motorsWereOn && !reached && railIsOn(RAIL_36V)) {
    railSet(RAIL_36V, false);
    problem(PB_FAIL, "motor drivers not reachable: 36 V rail switched off too");
  }
}

static void rail36Off() {
  writeOutputs(outCmd & ~MOTOR_MASK);
  railSet(RAIL_36V, false);
}

// A protective trip: the rail goes off and the fault stays until cleared.
static void trip(Rail r, Level lv, const String &why) {
  latch(lv, why);
  if (r == RAIL_12V) {
    outWant = 0;  // the motors can't run without U501 either
    rail12Off();
  } else if (r == RAIL_36V) {
    outWant &= ~MOTOR_MASK;
    rail36Off();
  } else {
    railSet(RAIL_5V, false);
    uint32_t now = millis();
    fiveTrips = now - fiveTripMs < 5000 ? fiveTrips + 1 : 1;
    fiveTripMs = now;
    if (fiveTrips >= 2) {
      fiveHeldOff = true;
      latch(LV_FAIL, "5 V kept off after repeated overload");
    } else {
      fiveRetryAt = now + 1000;  // back on once so the LED can show red
    }
  }
}

static void updateOutputs() {
  if (!railIsOn(RAIL_12V)) {
    outCmd = 0;
    return;
  }
  if (drvResync && chainReady()) {
    outputsWrite(0);  // U502 may still hold old states
    outCmd = 0;
    drvResync = false;
  }
  uint8_t allowed = 0;
  if (chainReady()) allowed |= FAN_MASK;
  if (chainReady() && rail36Ready()) allowed |= MOTOR_MASK;
  uint8_t target = outWant & ~outLatched & allowed;
  if (outCmd & ~target) writeOutputs(outCmd & target);
  uint8_t on = target & ~outCmd;
  if (on && millis() - lastOnMs >= OUTPUT_STAGGER_MS) {
    uint8_t bit = on & -on;  // one at a time: lowest first
    writeOutputs(outCmd | bit);
    lastOnMs = millis();
    if ((bit & MOTOR_MASK) && S.blowerBoost) blower.boost(BLOWER_BOOST_MS);
  }
}

// What an expression switched on is never restored at power-up.
static void saveWanted() {
  uint8_t keep = outWant & ~scriptOut;
  if (S.restoreOnBoot && S.savedOutputs != keep) {
    S.savedOutputs = keep;
    settingsChanged();
  }
}

String appSetRail(Rail r, bool on) {
  if (on == railIsOn(r)) return "";
  if (!on) {
    if (r == RAIL_12V) {
      outWant = 0;
      rail12Off();
    } else if (r == RAIL_36V) {
      outWant &= ~MOTOR_MASK;
      rail36Off();
    } else {
      railSet(RAIL_5V, false);
    }
    saveWanted();
    appLog("%s rail off", RAIL_NAMES[r]);
    return "";
  }
  if (otaActive) return "firmware update running";
  if (r == RAIL_5V && fiveHeldOff) return "5 V is held off by a fault: clear faults first";
  if (M.tempOk && r == RAIL_36V && M.tempC >= S.tempCritC)
    return "board too hot for the motors (" + String(M.tempC, 1) + " C)";
  if (M.chipOk && r == RAIL_36V && M.chipC >= S.chipCritC)
    return "ESP32 chip too hot for the motors (" + String(M.chipC, 1) + " C)";
  if (M.tempOk && r == RAIL_12V && M.tempC >= S.tempShutdownC)
    return "board too hot (" + String(M.tempC, 1) + " C)";
  if (!railSet(r, true)) {
    problem(PB_ERROR, "%s rail: converter not answering", RAIL_NAMES[r]);
    return String(RAIL_NAMES[r]) + " converter not answering";
  }
  if (r == RAIL_12V) drvResync = true;
  appLog("%s rail on", RAIL_NAMES[r]);
  return "";
}

static String setOutput(int i, bool on, bool byScript) {
  if (i < 0 || i >= OUTPUT_COUNT) return "output 1..8";
  uint8_t bit = 1 << i;
  if (!on) {
    outWant &= ~bit;
    scriptOut &= ~bit;
    if (!byScript) saveWanted();
    return "";
  }
  if (otaActive) return "firmware update running";
  if (outLatched & bit)
    return String(OUT_CONN[i]) + " was switched off by a fault: clear faults first";
  String e = appSetRail(RAIL_12V, true);  // U501 powers both drivers' data
  if (e.length()) return e;
  if (bit & MOTOR_MASK) {
    e = appSetRail(RAIL_36V, true);
    if (e.length()) return e;
  }
  if (byScript) {
    if (!(outWant & bit)) scriptOut |= bit;  // else the user's: stays theirs
  } else {
    if (!(outWant & bit)) appLog("%s (%s) on", OUT_CONN[i], S.outName[i]);
    scriptOut &= ~bit;
  }
  outWant |= bit;
  if (!byScript) saveWanted();
  return "";
}

String appSetOutput(int i, bool on) {
  return setOutput(i, on, false);
}

// Expressions switch outputs many times: no log line and no flash write.
String appScriptOutput(int i, bool on) {
  return setOutput(i, on, true);
}

// Fan speed = the 12 V rail voltage, all four fan groups together (the
// drivers only switch them on and off). Not saved: the Rails setting comes
// back at power-up.
String appScriptFanSpeed(int pct) {
  uint32_t mv = (uint32_t)RAIL_12V_MAX_MV * constrain(pct, 0, 100) / 100;
  mv = constrain(mv, (uint32_t)RAIL_12V_MIN_MV, (uint32_t)RAIL_12V_MAX_MV);
  if (!rail12SetMv(mv)) return "12 V converter not answering";
  return "";
}

int appFanSpeedPct() {
  return (rail12Mv() * 100 + RAIL_12V_MAX_MV / 2) / RAIL_12V_MAX_MV;
}

String appSetGroup(const String &g, bool on) {
  uint8_t mask = g == "fans" ? FAN_MASK : g == "motors" ? MOTOR_MASK
                                        : g == "all"    ? 0xFF
                                                        : 0;
  if (!mask) return "group: fans, motors or all";
  for (int i = 0; i < OUTPUT_COUNT; i++)
    if (mask >> i & 1) {
      String e = appSetOutput(i, on);
      if (e.length() && on) return e;
    }
  return "";
}

String appSet12Mv(uint32_t mv) {
  if (mv < RAIL_12V_MIN_MV || mv > RAIL_12V_MAX_MV)
    return "12 V rail: " + String(RAIL_12V_MIN_MV) + ".." +
           String(RAIL_12V_MAX_MV) + " mV";
  if (!rail12SetMv(mv)) return "12 V converter not answering";
  S.v12Mv = mv;
  settingsChanged();
  return "";
}

String appSet36V(int v) {
  if (v && (v < RAIL_36V_MIN_V || v > RAIL_36V_MAX_V))
    return "36 V rail: 0 (resistor setting) or " + String(RAIL_36V_MIN_V) +
           ".." + String(RAIL_36V_MAX_V) + " V";
  if (!rail36SetV(v)) return "36 V converter not answering";
  S.v36V = v;
  settingsChanged();
  return "";
}

String appAllOff() {
  scriptsStopAll("all off");
  outWant = 0;
  rail12Off();
  railSet(RAIL_36V, false);
  saveWanted();
  appLog("all off");
  return "";
}

void appClearFaults() {
  nLatched = 0;
  outLatched = 0;
  fiveTrips = 0;
  fiveRetryAt = 0;
  if (fiveHeldOff || !railIsOn(RAIL_5V)) railSet(RAIL_5V, true);
  fiveHeldOff = false;
  if (safetyTrip()) safetyClear();  // the digital levels are set: release
  tripSeen = 0;
  if (railIsOn(RAIL_36V)) boost.clearFaults();
  monFlags();  // read = clear
  drv.clearFaultPending();
  appLog("faults cleared");
}

void appOtaStarting() {
  scriptsStopAll("firmware update");
  otaActive = true;
  outWant = 0;
  rail12Off();
  railSet(RAIL_36V, false);
}

void appOtaFinished() {
  otaActive = false;
}

// The hardware is already off (ULP, watchdog interrupt or emergency stop):
// bring the program's view in line and latch the fault.
static void safetyTripped(uint16_t t) {
  tripSeen = t;
  outWant = 0;
  outCmd = 0;
  railSet(RAIL_36V, false);
  railSet(RAIL_12V, false);
  if (t != SAFETY_TRIP_TEMP) railSet(RAIL_5V, false);
  latch(LV_FAIL, String(safetyTripName(t)) + ": power cut");
}

void appEmergencyStop() {
  outputsWrite(0);  // through U501 to U502 while 12 V is still up
  safetyEmergencyStop();
  safetyTripped(SAFETY_TRIP_MANUAL);
}

bool appSelfTestOk() {
  return evaluated && M.tempOk && M.monOk && pdReady() && safetyUlpRunning();
}

uint8_t appOutputsWanted() {
  return outWant;
}
uint8_t appOutputsOn() {
  return outCmd;
}

// ---- USB-PD --------------------------------------------------------------------------------
static uint32_t offeredMa(uint32_t mv) {
  for (int i = 0; i < M.nCaps; i++)
    if (M.caps[i].type == PDO_FIXED && M.caps[i].maxMv == mv)
      return M.caps[i].maxMa;
  return 0;
}

static void readPd() {
  M.pdOk = pdReady() && pd.contract(M.c);
  if (!M.pdOk) return;
  pd.typeCStatus(M.tc);
  pd.pdStatus(M.ps);
  M.nCaps = pd.cachedSourceCapabilities(M.caps, CYPD3177::MAX_PDOS);
}

static String pdCheck(uint32_t mv) {
  if (mv && mv != 5000 && mv != 9000 && mv != 12000 && mv != 15000 &&
      mv != 20000)
    return "PD voltage: 0 (SW101 setting), 5000, 9000, 12000, 15000 or 20000";
  if (otaActive) return "firmware update running";
  if (!pdBegin()) return "USB-PD controller not answering";
  return "";
}

String appPdRequestLater(uint32_t mv, bool save) {
  String e = pdCheck(mv);
  if (e.length()) return e;
  if (pdQueued || (pdLast.pending && pdLast.any)) return "a USB-PD request is already running";
  pdQueued = true;
  pdQueuedMv = mv;
  pdQueuedSave = save;
  pdLast = {true, true, false, mv, ""};
  return "";
}

String appPdRequest(uint32_t mv, bool save) {
  String e = pdCheck(mv);
  if (e.length()) return e;
  pdLast = {true, true, false, mv, ""};
  safetyGraceMs(10000);  // this blocks for up to about 6 s

  // VBUS drops while the contract changes: nothing may draw from it.
  bool was12 = railIsOn(RAIL_12V), was36 = railIsOn(RAIL_36V);
  rail12Off();
  railSet(RAIL_36V, false);
  railSet(RAIL_5V, false);
  String msg;
  bool ok = false;
  if (mv && !M.nCaps) {  // ask the charger what it offers
    Pdo caps[CYPD3177::MAX_PDOS];
    safetyFeedAll();
    if (pd.sourceCapabilities(caps, CYPD3177::MAX_PDOS)) {
      delay(300);  // Get_Source_Cap makes the chip negotiate again
      pd.poll();
    }
    readPd();
  }
  uint32_t ma = mv ? offeredMa(mv) : 0;
  if (mv && !ma) {
    msg = "the charger doesn't offer " + String(mv / 1000) + " V";
  } else {
    safetyFeedAll();
    uint8_t r = mv ? pd.requestFixed(mv, ma) : pd.restoreDefaultSinkPdos();
    if (r != RESP_SUCCESS) {
      msg = String("request refused: ") + responseName(r);
    } else {
      Contract c;
      safetyFeedAll();
      ok = pd.waitContract(c) && c.pd && (!mv || c.mv == mv);
      uint32_t t0 = millis();
      bool good = false;
      while (ok && !good && millis() - t0 < 1000) {
        uint32_t v = pd.busVoltageMv();
        good = v * 10 >= c.mv * 9 && v * 10 <= c.mv * 11 && pdSwitchOn();
        if (!good) delay(20);
        safetyFeedAll();
      }
      ok = ok && good;
      if (!ok) msg = "no new contract";
    }
  }
  railSet(RAIL_5V, true);
  if (was12) appSetRail(RAIL_12V, true);  // the wanted outputs follow
  if (was36) appSetRail(RAIL_36V, true);
  readPd();
  if (ok)
    appLog("USB-PD request %s V: done", mv ? String(mv / 1000).c_str() : "default");
  else
    problem(PB_ERROR, "USB-PD request %s V: %s", mv ? String(mv / 1000).c_str() : "default",
            msg.c_str());
  pdLast = {true, false, ok, mv, ok ? String("done") : msg};
  if (ok && save) {
    S.pdRequestMv = mv;
    settingsChanged();
  }
  return msg;
}

// ---- Applying settings -----------------------------------------------------------------------
static void applyBlower() {
  blower.setMinDuty(S.blowerMinPct);
  blower.setMaxDuty(S.blowerMaxPct);
  if (S.blowerAuto)
    blower.setCurve(S.blowerOffC, S.blowerStartC, S.blowerFullC);
  else
    blower.setDuty(S.blowerDutyPct);
}

// INA3221 warning and critical limits, in MonCh order.
static void limitsMa(uint32_t warn[MON_COUNT], uint32_t crit[MON_COUNT]) {
  warn[MON_12V] = S.i12WarnMa;
  crit[MON_12V] = S.i12CritMa;
  warn[MON_5V] = S.i5WarnMa;
  crit[MON_5V] = S.i5CritMa;
  warn[MON_36IN] = S.i36WarnMa;
  crit[MON_36IN] = S.i36CritMa;
}

static void applyLimits() {
  uint32_t warn[MON_COUNT], crit[MON_COUNT];
  limitsMa(warn, crit);
  monSetLimits(warn, crit);
  // The TMP102 ALERT pin marks the shutdown temperature: the ULP safety
  // monitor cuts 12 V and 36 V on it even if this program doesn't.
  tempSetAlert(S.tempShutdownC, S.tempShutdownC - 5);
}

// ---- Monitoring -----------------------------------------------------------------------------
static void readFast() {
  bool ok = true;
  for (int ch = 0; ch < MON_COUNT; ch++) {
    if (monRead((MonCh)ch, M.mv[ch], M.ma[ch]))
      M.avgMa[ch] += 0.25f * (M.ma[ch] - M.avgMa[ch]);
    else
      ok = false;
  }
  M.monOk = ok;
  M.drvOk = true;
  if (chainReady()) {
    DRV81646::Status st;
    bool rd = outputsRead(st) && st.ok;
    // U502 may be unpowered (36 V off at a 5 V input): then the chain
    // reads all ones. Only a problem when both rails are on.
    if (!rd || st.noResponse) {
      M.drvOk = !rail36Ready();
    } else {
      M.drvState = st.state;
      uint8_t f = st.fault & outCmd;
      for (int c = 0; f && c < OUTPUT_COUNT; c++)
        if (f >> c & 1) {
          outLatched |= 1 << c;
          outWant &= ~(1 << c);
          latch(LV_SHORT, String("short or overheating on ") + OUT_CONN[c] +
                              " (" + S.outName[c] + ")");
        }
      if (f) writeOutputs(outCmd & ~f);
    }
  }
  M.buckStatus = rail12Ready() ? rail12Status() : 0;
  M.boostStatus = 0;
  if (rail36Ready()) {
    M.boostStatus = boost.status();
    M.boostState = boost.state();
    if (M.boostStatus > 0) boost.clearFaults();  // flags are latched
  }
}

// A condition that has just appeared goes into the problem log (and the
// event log), unless it was kept within PROBLEM_REPEAT_MS. Not in the first
// PROBLEM_START_MS: a chip may still be starting (latched faults are kept).
static void noteNewConditions() {
  static uint32_t before[MAX_CURRENT];
  static int nBefore;
  if (millis() < PROBLEM_START_MS) return;
  uint32_t now[MAX_CURRENT];
  for (int i = 0; i < nCurrent; i++) {
    const char *t = current[i].text.c_str();
    now[i] = problemKey(t);
    bool was = false;
    for (int j = 0; j < nBefore; j++) was |= before[j] == now[i];
    if (!was && problemRecord(pbLevel(current[i].lv), t, false)) appLog("%s", t);
  }
  memcpy(before, now, nCurrent * sizeof now[0]);
  nBefore = nCurrent;
}

static void evaluate() {
  nCurrent = 0;
  if (!M.tempOk) cur(LV_FAIL, "temperature sensor (TMP102) not answering");
  if (!M.monOk) cur(LV_FAIL, "current monitor (INA3221) not answering");
  if (!pdReady()) cur(LV_FAIL, "USB-PD controller (CYPD3177) not answering");
  if (!M.drvOk) cur(LV_FAIL, "output drivers (DRV81646) not answering");
  int flags = M.monOk ? monFlags() : 0;
  if (flags < 0) flags = 0;

  // 12 V rail
  if (rail12Ready()) {
    int b = M.buckStatus;
    uint32_t mv = M.mv[MON_12V];
    if (b < 0) {
      cur(LV_FAIL, "12 V converter (TPS55289) not answering");
    } else if (b & TPS55289::ST_SCP) {
      trip(RAIL_12V, LV_SHORT, "12 V short circuit");
    } else if (b & TPS55289::ST_OVP) {
      trip(RAIL_12V, LV_FAIL, "12 V overvoltage");
    } else if (flags & MON_CRIT(MON_12V)) {
      if (mv < rail12Mv() / 2)
        trip(RAIL_12V, LV_SHORT, "12 V short (" + volts(mv) + ")");
      else
        trip(RAIL_12V, LV_FAIL,
             "12 V over " + amps(S.i12CritMa) + " (" + amps(M.ma[MON_12V]) + ")");
    } else if (b & TPS55289::ST_OCP) {
      trip(RAIL_12V, LV_FAIL, "12 V converter current limit reached");
    }
  }
  if (rail12Ready() && M.monOk) {
    if (M.avgMa[MON_12V] >= S.i12WarnMa || (flags & MON_WARN(MON_12V)))
      cur(LV_WARN, "12 V current high: " + amps(M.avgMa[MON_12V]));
    uint32_t mv = M.mv[MON_12V], want = rail12Mv();
    if (settled(RAIL_12V, 500) && (mv * 10 < want * 9 || mv * 10 > want * 11))
      cur(LV_FAIL, "12 V out of range: " + volts(mv));
  }

  // 5 V rail
  if (fiveRetryAt && (int32_t)(millis() - fiveRetryAt) >= 0) {
    fiveRetryAt = 0;
    railSet(RAIL_5V, true);
  }
  if (railIsOn(RAIL_5V) && settled(RAIL_5V, 200)) {
    if (flags & MON_CRIT(MON_5V)) {
      if (M.mv[MON_5V] < 2500)
        trip(RAIL_5V, LV_SHORT, "5 V short (" + volts(M.mv[MON_5V]) + ")");
      else
        trip(RAIL_5V, LV_FAIL,
             "5 V over " + amps(S.i5CritMa) + " (" + amps(M.ma[MON_5V]) + ")");
    } else if (M.monOk) {
      if (M.avgMa[MON_5V] >= S.i5WarnMa || (flags & MON_WARN(MON_5V)))
        cur(LV_WARN, "5 V current high: " + amps(M.avgMa[MON_5V]));
      if (!railPin(RAIL_5V) || M.mv[MON_5V] < 4500)
        cur(LV_FAIL, "5 V low: " + volts(M.mv[MON_5V]));
    }
  }

  // 36 V rail
  if (rail36Ready()) {
    int s = M.boostStatus;
    uint8_t st = M.boostState;
    if (s < 0) {
      cur(LV_FAIL, "36 V converter (LM51261A) not answering");
    } else if (s & LM51261A::ST_ICL) {
      trip(RAIL_36V, LV_SHORT, "36 V peak current limit (short or stalled motor)");
    } else if ((s & (LM51261A::ST_TSD | LM51261A::ST_VOUT_OVP |
                     LM51261A::ST_VOUT_UVP | LM51261A::ST_HB |
                     LM51261A::ST_CML)) ||
               st == LM51261A::FAULT || st == LM51261A::THERMAL_SHUTDOWN ||
               st == LM51261A::HB_FAULT || st == LM51261A::VCC_FAULT) {
      trip(RAIL_36V, LV_FAIL,
           "36 V converter fault: " +
               (s > 0 ? LM51261A::statusString(s)
                      : String(LM51261A::stateName(st))));
    } else {
      if (s & LM51261A::ST_ILIM) M.boostIlimMs = millis() | 1;
      if (s & LM51261A::ST_TSD_WARN) M.boostHotMs = millis() | 1;
      if (!railPin(RAIL_36V)) cur(LV_FAIL, "36 V converter nFAULT low");
    }
    if (M.boostIlimMs && millis() - M.boostIlimMs < 3000)
      cur(LV_WARN, "36 V input current limit (heavy load)");
    if (M.boostHotMs && millis() - M.boostHotMs < 3000)
      cur(LV_WARN, "36 V converter hot");
  }

  // 36 V converter input (INA3221 channel 3: R402 from VBUS). Current can
  // flow with the converter off: VBUS reaches +36V through L401 and the
  // high-side FET's diode, so this is checked whether the rail is on or not.
  if (M.monOk) {
    float avg = M.avgMa[MON_36IN];
    bool idle = !railIsOn(RAIL_36V) && !(outCmd & MOTOR_MASK);
    if (flags & MON_CRIT(MON_36IN)) {
      if (!idle)
        trip(RAIL_36V, LV_FAIL,
             "36 V input over " + amps(S.i36CritMa) + " (" + amps(M.ma[MON_36IN]) + ")");
      else  // nothing left to switch off: only unplugging stops it
        trip(RAIL_36V, LV_SHORT,
             "36 V side draws over " + amps(S.i36CritMa) +
                 " with the converter off: short on +36V or J401? Unplug USB-C");
    } else if (avg >= S.i36WarnMa || (flags & MON_WARN(MON_36IN))) {
      cur(LV_WARN, "36 V input current high: " + amps(avg));
    } else if (idle && avg >= I36_IDLE_MA) {
      cur(LV_WARN, "36 V side draws current with the converter off: " + amps(avg) +
                       " (a load on J401?)");
    }
    // The 36 V input alone over what the charger offers
    uint32_t budget = M.pdOk && M.c.attached ? M.c.ma : 0;  // Type-C current without PD
    if (budget && avg > budget)
      cur(LV_WARN, "36 V input over the charger's current: " + amps(avg) + " of " +
                       amps(budget));
  }

  // Temperature
  if (M.tempOk) {
    float t = M.tempC;
    String ts = String(t, 1) + " C";
    if (t >= S.tempShutdownC && (railIsOn(RAIL_12V) || railIsOn(RAIL_36V))) {
      trip(RAIL_12V, LV_FAIL, "board at " + ts + ": fans and motors off");
      trip(RAIL_36V, LV_FAIL, "board at " + ts + ": fans and motors off");
    } else if (t >= S.tempCritC && railIsOn(RAIL_36V)) {
      trip(RAIL_36V, LV_FAIL, "board at " + ts + ": motors off");
    }
    if (t >= S.tempCritC)
      cur(LV_FAIL, "board temperature critical: " + ts);
    else if (t >= S.tempWarnC)
      cur(LV_WARN, "board temperature high: " + ts);
  }

  // ESP32-S3 chip (its own sensor). The module is rated for 65 C air; the
  // chip reads warmer than that air (config.h).
  if (!M.chipOk) {
    cur(LV_WARN, "ESP32 chip temperature not readable");
  } else {
    String ts = String(M.chipC, 1) + " C";
    if (M.chipC >= S.chipCritC && railIsOn(RAIL_36V))
      trip(RAIL_36V, LV_FAIL, "ESP32 chip at " + ts + ": motors off");
    if (M.chipC >= S.chipCritC)
      cur(LV_FAIL, "ESP32 chip temperature critical: " + ts);
    else if (M.chipHot)
      cur(LV_WARN, "ESP32 chip temperature high: " + ts + " (blower full speed)");
  }

  if (blower.stalled()) cur(LV_WARN, "case blower stalled");
  if (M.pdOk && M.c.attached && !M.c.pd)
    cur(LV_WARN, "USB-C supply has no PD: 5 V only");
  noteNewConditions();
  evaluated = true;
}

// ---- LEDs ---------------------------------------------------------------------------------------
// ---- Colour and light ----------------------------------------------------------------------------
// Colours are coded like sRGB (what a colour picker shows); the LEDs' PWM is
// linear in light. Brightness, dimming, fades and effects are amounts of
// light, so they work in light and the result is coded again. A power law
// scales the three channels alike: a colour keeps its hue at any brightness.
// Only the last step, toPwm(), turns a coded colour into PWM.
static float toLight(uint8_t v) {  // coded 0..255 -> light 0..1
  static float lut[256];
  static bool ready;
  if (!ready) {
    for (int i = 0; i < 256; i++) lut[i] = powf(i / 255.0f, LED_GAMMA);
    ready = true;
  }
  return lut[v];
}

static uint32_t fromLight(float x) {  // light 0..1 -> coded 0..255
  if (!(x > 0)) return 0;
  if (x >= 1) return 255;
  return (uint32_t)(powf(x, 1 / LED_GAMMA) * 255 + 0.5f);
}

static uint32_t dim(uint32_t c, float k) {  // k = share of the light, 0..1
  float f = k > 0 ? powf(min(k, 1.0f), 1 / LED_GAMMA) : 0;
  uint32_t out = 0;
  for (int sh = 0; sh <= 16; sh += 8)
    out |= (uint32_t)((c >> sh & 0xFF) * f + 0.5f) << sh;
  return out;
}

static uint32_t scale(uint32_t c, uint8_t pct) {  // pct = share of the light
  return dim(c, pct / 100.0f);
}

static uint32_t toPwm(uint32_t c, float k) {  // coded colour, times k in light
  uint32_t out = 0;
  for (int sh = 0; sh <= 16; sh += 8)
    out |= (uint32_t)(toLight(c >> sh & 0xFF) * k * 255 + 0.5f) << sh;
  return out;
}

// ---- Ambient light --------------------------------------------------------------------------------
// The eyes' light for the light measured, on a coded (perceived) scale: 1 at
// or above lightBrightLux, the dark share at or below lightDarkLux, and in
// between even steps of log(lux), the way the eye sees light. Smoothed in
// updateLeds(), so a change takes about a second.
static float lightLevel = 1;  // coded, smoothed
static float lightK = 1;      // the same as a share of light: what the eyes get

static float lightTarget() {
  if (!S.lightOn || !M.lightOk) return 1;
  float dark = powf(S.lightDarkPct / 100.0f, 1 / LED_GAMMA);
  float x = M.lux <= S.lightDarkLux     ? 0
            : M.lux >= S.lightBrightLux ? 1
                                        : logf(M.lux / S.lightDarkLux) /
                                              logf((float)S.lightBrightLux / S.lightDarkLux);
  return dark + (1 - dark) * x;
}

static void readLight() {
  float lux;
  int r = M.lightFound ? lightRead(lux) : lightBegin() ? 0 : -1;
  if (r < 0) {
    if (M.lightFound && ++M.lightMisses >= LIGHT_MISSES) {
      M.lightFound = M.lightOk = false;
      appLog("light sensor on J202 not answering");
    }
    return;
  }
  if (!M.lightFound) appLog("light sensor found on J202 (VEML7700)");
  M.lightFound = true;
  M.lightMisses = 0;
  if (r > 0) {
    M.lux = lux;
    M.lightOk = true;
  }
}

String appLightText() {
  String s = !M.lightFound ? String("no light sensor on J202")
             : M.lightOk   ? String(M.lux, M.lux < 10 ? 1 : 0) + " lx"
                           : String("light sensor starting");
  if (lightK < 0.995f) s += ", eyes at " + String(lroundf(lightK * 100)) + " % of their light";
  return s;
}

static uint32_t statusColor() {
  if (otaActive) return 0x00FFFF;
  if (!evaluated) return 0x404040;
  switch (appLevel()) {
    case LV_OK:
      return 0x00FF00;
    case LV_WARN:
      return 0xFFA000;
    case LV_FAIL:
      return 0xFF0000;
    default:
      return (millis() / BLINK_MS) & 1 ? 0 : 0xFF0000;
  }
}

// ---- Eye effects ---------------------------------------------------------------------------------
// The eyes show their settings (colour, brightness, effect, speed) unless an
// expression has set a look of its own. A change can fade over fadeMs.
static bool exprEyes;
static xs::Eyes exprLook;
static uint32_t exprColor[MAX_LED_LIST];  // its colour for each eye
static uint32_t exprT0;
static uint32_t eyeShown[MAX_LED_LIST];  // what each eye shows now
static uint32_t fadeFrom[MAX_LED_LIST], fadeT0, fadeMs;

static float rnd();
static uint32_t hue(float h);

// Random colours: bright and fully coloured. "each": the eyes at least 60
// degrees apart on the colour wheel, so they differ visibly.
static void randomColors(uint32_t *out, bool each) {
  float h = 360 * rnd();
  for (int i = 0; i < MAX_LED_LIST; i++) {
    out[i] = hue(h);
    if (each) h += 60 + 240 * rnd();
  }
}

void appScriptEyes(const xs::Eyes *e) {
  memcpy(fadeFrom, eyeShown, sizeof fadeFrom);
  fadeT0 = millis();
  fadeMs = e ? e->fadeMs : 0;
  exprEyes = e && e->fx != xs::FX_NORMAL;
  if (!exprEyes) return;
  exprLook = *e;
  exprT0 = millis();
  for (int i = 0; i < MAX_LED_LIST; i++) exprColor[i] = e->hasColor ? e->color : S.eyeColor[i];
  if (e->random) randomColors(exprColor, e->random == xs::RANDOM_EACH);
}

static uint32_t mix(uint32_t a, uint32_t b, float k) {  // a at 0, b at 1, in light
  uint32_t out = 0;
  for (int sh = 0; sh <= 16; sh += 8) {
    float x = toLight(a >> sh & 0xFF), y = toLight(b >> sh & 0xFF);
    out |= fromLight(x + (y - x) * k) << sh;
  }
  return out;
}

static uint32_t hue(float h) {  // 0..360, full colour
  h = fmodf(h, 360) / 60;
  float x = 1 - fabsf(fmodf(h, 2) - 1);
  float r, g, b;
  switch ((int)h) {
    case 0: r = 1, g = x, b = 0; break;
    case 1: r = x, g = 1, b = 0; break;
    case 2: r = 0, g = 1, b = x; break;
    case 3: r = 0, g = x, b = 1; break;
    case 4: r = x, g = 0, b = 1; break;
    default: r = 1, g = 0, b = x; break;
  }
  return (uint32_t)(r * 255) << 16 | (uint32_t)(g * 255) << 8 | (uint32_t)(b * 255);
}

static float rnd() {
  return (esp_random() & 0xFFFF) / 65535.0f;
}

// Flicker: both eyes together, like a failing light. Fire: each eye on its
// own, red to orange.
static struct {
  uint32_t next;
  float level = 1;
} flick;
static struct {
  uint32_t next;
  float level, target, h, targetH;
} fire[MAX_LED_LIST];

static void effectTick(uint8_t fx, uint32_t period, uint32_t now) {
  if (fx == xs::FX_FLICKER && (int32_t)(now - flick.next) >= 0) {
    float r = rnd();
    flick.level = r < 0.06f ? 0 : r < 0.25f ? 0.1f + 0.3f * rnd() : 0.7f + 0.3f * rnd();
    flick.next = now + (uint32_t)(period / 12.0f * (0.4f + 1.2f * rnd()));
  }
  if (fx == xs::FX_FIRE)
    for (auto &f : fire) {
      if ((int32_t)(now - f.next) >= 0) {
        f.target = 0.45f + 0.55f * rnd();
        f.targetH = 35 * rnd();
        f.next = now + (uint32_t)(period / 8.0f * (0.5f + rnd()));
      }
      f.level += (f.target - f.level) * 0.25f;
      f.h += (f.targetH - f.h) * 0.25f;
    }
}

static uint32_t effectColor(uint8_t fx, int eye, uint32_t t, uint32_t period, uint32_t c1,
                            uint32_t c2) {
  switch (fx) {
    case xs::FX_STEADY:
      return c1;
    case xs::FX_THROB: {
      float x = 0.5f - 0.5f * cosf(2 * PI * (t % period) / period);
      return c2 ? mix(c2, c1, x) : dim(c1, 0.03f + 0.97f * x * x);
    }
    case xs::FX_BLINK:
      return t % period < period / 2 ? c1 : c2;
    case xs::FX_RAINBOW:  // one turn of the colour wheel in 4 periods
      return hue(360.0f * (t % (4 * period)) / (4 * period));
    case xs::FX_FLICKER:
      return dim(c1, flick.level);
    case xs::FX_FIRE:
      return dim(hue(fire[eye].h), fire[eye].level);
    default:
      return 0;
  }
}

static void updateLeds() {
  static uint32_t last[LED_MAX], lastSend;
  uint32_t px[LED_MAX] = {0};
  int n = 0;
  uint32_t now = millis();
  static uint32_t lastMs;
  float dt = (float)(now - lastMs);
  lastMs = now;
  lightLevel += (lightTarget() - lightLevel) * (1 - expf(-dt / LIGHT_TAU_MS));
  lightK = powf(lightLevel, LED_GAMMA);
  uint32_t sc = toPwm(scale(statusColor(), S.statusBrightness), S.lightStatus ? lightK : 1);
  for (int i = 0; i < S.nStatusLeds; i++) {
    uint8_t k = S.statusLeds[i];
    if (k >= LED_MAX) continue;
    px[k] = sc;
    n = max(n, k + 1);
  }
  bool ex = exprEyes;
  uint8_t fx = ex ? exprLook.fx : S.eyesOn ? S.eyeEffect : (uint8_t)xs::FX_OFF;
  uint32_t period = ex && exprLook.periodMs ? exprLook.periodMs : xs::speedToMs(S.eyeSpeed);
  uint8_t pct = ex && exprLook.pct != xs::SETTINGS_PCT ? exprLook.pct : S.eyeBrightness;
  uint32_t t = ex ? now - exprT0 : now;
  float fade = fadeMs && now - fadeT0 < fadeMs ? (now - fadeT0) / (float)fadeMs : 1;
  effectTick(fx, period, now);
  for (int i = 0; i < S.nEyeLeds; i++) {
    uint8_t k = S.eyeLeds[i];
    if (k >= LED_MAX) continue;
    uint32_t c1 = ex ? exprColor[i] : S.eyeColor[i];
    uint32_t c2 = ex && exprLook.hasColor2 ? exprLook.color2 : 0;
    uint32_t c = scale(effectColor(fx, i, t, period, c1, c2), pct);
    if (fade < 1) c = mix(fadeFrom[i], c, fade);
    eyeShown[i] = c;
    px[k] = toPwm(c, lightK);
    n = max(n, k + 1);
  }
  // Resend every second as well: the LEDs lose their colour when 5 V drops.
  if (memcmp(px, last, sizeof px) || millis() - lastSend > 1000) {
    ledsShow(px, n);
    memcpy(last, px, sizeof px);
    lastSend = millis();
  }
}

// ---- Setup and loop -----------------------------------------------------------------------------
static void pdEventLog(const char *text) {
  appLog("USB-PD: %s", text);
}

void appBegin() {
  if (!lockMtx) lockMtx = xSemaphoreCreateRecursiveMutex();
  uint32_t warn[MON_COUNT], crit[MON_COUNT];
  limitsMa(warn, crit);
  if (!monBegin(warn, crit))
    problem(PB_ERROR, "current monitor (INA3221) not answering");
  tempSetAlert(S.tempShutdownC, S.tempShutdownC - 5);
  rail12SetMv(S.v12Mv);
  rail36SetV(S.v36V);
  applyBlower();
  pdOnEvent(pdEventLog);
  bootMs = millis();
  appLog("%s %s started, last reset: %s", APP_NAME, APP_VERSION,
         safetyResetReason());
  if (safetyBootUnclean()) {
    bootUnclean = true;
    String why = safetyBootTrip() ? safetyTripName(safetyBootTrip())
                                  : safetyResetReason();
    latch(LV_FAIL, "restarted after " + why + ": outputs left off");
  }
  String e = boardClearDrivers();
  if (e.length()) latch(LV_FAIL, "start-up: " + e);
}

static void bootSteps() {
  if (bootPhase == 0) {  // wait for the charger, then ask for the voltage
    bool timeUp = millis() - bootMs > 4000;
    if (!S.pdRequestMv) {
      bootPhase = 1;
    } else if (M.pdOk && M.c.pd) {
      if (M.c.mv != S.pdRequestMv) appPdRequest(S.pdRequestMv, false);
      bootPhase = 1;
    } else if (timeUp) {
      problem(PB_WARN, "no PD contract: %u mV not requested", S.pdRequestMv);
      bootPhase = 1;
    }
  }
  if (bootPhase == 1) {
    if (S.restoreOnBoot && S.savedOutputs && !bootUnclean) {
      for (int i = 0; i < OUTPUT_COUNT; i++)
        if (S.savedOutputs >> i & 1) appSetOutput(i, true);
      appLog("outputs restored: 0x%02X", S.savedOutputs);
    }
    bootPhase = 2;
  }
}

void appLoop() {
  static uint32_t tFast, tTemp, tPd, tLed, tPdRetry, bootHeld;
  static uint32_t tLight = 0u - LIGHT_PROBE_MS;  // look for the sensor at once
  uint32_t now = millis();
  pdPoll();
  if (now - tTemp >= TEMP_MS) {
    tTemp = now;
    M.tempOk = tempRead(M.tempC);
    M.chipOk = chipTempRead(M.chipC);
    if (!M.chipOk || M.chipC < S.chipWarnC - CHIP_HYST_C) M.chipHot = false;
    else if (M.chipC >= S.chipWarnC) M.chipHot = true;
    // A hot chip runs the blower at full speed, whatever the board reads.
    if (M.chipHot)
      blower.setTemperature(M.tempOk ? max(M.tempC, S.blowerFullC) : S.blowerFullC);
    else if (M.tempOk)
      blower.setTemperature(M.tempC);
  }
  if (now - tLight >= (M.lightFound ? LIGHT_MS : LIGHT_PROBE_MS)) {
    tLight = now;
    readLight();
  }
  if (now - tPd >= PD_MS) {
    tPd = now;
    if (!pdReady() && now - tPdRetry > 5000) {
      tPdRetry = now;
      pdBegin();
    }
    readPd();
  }
  // A fault interrupt (DRV81646, INA3221, TPS55289, LM51261A) skips the wait.
  bool irq = faultsPending();
  if (irq || now - tFast >= MONITOR_MS) {
    tFast = now;
    readFast();
    evaluate();
  }
  uint16_t t = safetyTrip();
  if (t && t != tripSeen) safetyTripped(t);
  if (pdQueued) {  // asked for by the web task
    pdQueued = false;
    appPdRequest(pdQueuedMv, pdQueuedSave);
  }
  if (bootPhase < 2 && evaluated) bootSteps();
  scriptsLoop();  // buttons and expressions: their commands apply just below
  updateOutputs();
  blower.update();
  if (now - tLed >= 20) {
    tLed = now;
    updateLeds();
  }
  // BOOT button (pen hole "BOOT") held 2 s: clear faults.
  if (bootButtonDown()) {
    if (!bootHeld) bootHeld = now | 1;
    if (bootHeld != 1 && now - bootHeld > 2000) {
      appClearFaults();
      bootHeld = 1;  // once per press
    }
  } else {
    bootHeld = 0;
  }
}

// ---- JSON ---------------------------------------------------------------------------------------------
static String hexColor(uint32_t c) {
  char b[8];
  snprintf(b, sizeof b, "#%06lX", (unsigned long)(c & 0xFFFFFF));
  return b;
}
static bool parseColor(JsonVariantConst v, uint32_t &c) {
  if (!v.is<const char *>()) return false;
  const char *s = v.as<const char *>();
  if (*s == '#') s++;
  if (strlen(s) != 6) return false;
  char *end;
  c = strtoul(s, &end, 16);
  return *end == 0;
}
static auto num(float v, int digits) {
  return serialized(String(v, digits));
}

static const char *pdoTypeName(PdoType t) {
  static const char *const n[] = {"fixed", "variable", "battery", "pps",
                                  "epr_avs", "spr_avs", "unknown"};
  return n[t <= PDO_UNKNOWN ? t : PDO_UNKNOWN];
}

void appInfoJson(JsonDocument &d) {
  d["api"] = API_VERSION;
  d["app"] = APP_NAME;
  d["version"] = APP_VERSION;
  d["board"] = "Power-5v-12v-24v-small";
  JsonArray o = d["outputs"].to<JsonArray>();
  for (int i = 0; i < OUTPUT_COUNT; i++) {
    JsonObject x = o.add<JsonObject>();
    x["id"] = i + 1;
    x["connector"] = OUT_CONN[i];
    x["group"] = i < 4 ? "fans" : "motors";
    x["rail"] = i < 4 ? "12v" : "36v";
  }
  JsonObject l = d["limits"].to<JsonObject>();
  l["v12MinMv"] = RAIL_12V_MIN_MV;
  l["v12MaxMv"] = RAIL_12V_MAX_MV;
  l["v36MinV"] = RAIL_36V_MIN_V;
  l["v36MaxV"] = RAIL_36V_MAX_V;
  l["i12MaxMa"] = I12_MAX_MA;
  l["i5MaxMa"] = I5_MAX_MA;
  l["i36MaxMa"] = I36_MAX_MA;
  l["tempMinC"] = TEMP_LIMIT_MIN_C;
  l["tempMaxC"] = TEMP_LIMIT_MAX_C;
  l["chipMinC"] = CHIP_LIMIT_MIN_C;
  l["chipMaxC"] = CHIP_LIMIT_MAX_C;
  l["ledMax"] = LED_MAX;
  l["ledListMax"] = MAX_LED_LIST;
  JsonArray p = l["pdMv"].to<JsonArray>();
  for (int v : {0, 5000, 9000, 12000, 15000, 20000}) p.add(v);
  JsonArray fx = d["eyeEffects"].to<JsonArray>();
  for (int i = 0; i < xs::FX_SETTABLE; i++) fx.add(xs::fxName(i));
  d["buttons"] = BUTTON_COUNT;
}

void appStatusJson(JsonDocument &d) {
  d["api"] = API_VERSION;
  d["uptimeS"] = millis() / 1000;
  Level lv = appLevel();
  JsonObject h = d["health"].to<JsonObject>();
  h["level"] = levelName(lv);
  static const char *const led[] = {"green", "yellow", "red", "red-blink"};
  h["led"] = led[lv];
  JsonArray a = h["latched"].to<JsonArray>();
  for (int i = 0; i < nLatched; i++) {
    JsonObject m = a.add<JsonObject>();
    m["level"] = levelName(latched[i].lv);
    m["text"] = latched[i].text;
  }
  a = h["active"].to<JsonArray>();
  for (int i = 0; i < nCurrent; i++) {
    JsonObject m = a.add<JsonObject>();
    m["level"] = levelName(current[i].lv);
    m["text"] = current[i].text;
  }

  safetyJson(d["safety"].to<JsonObject>());
  fwJson(d["firmware"].to<JsonObject>());

  JsonObject t = d["temperature"].to<JsonObject>();
  t["ok"] = M.tempOk;
  if (M.tempOk) t["boardC"] = num(M.tempC, 1);
  t["warnC"] = num(S.tempWarnC, 1);
  t["critC"] = num(S.tempCritC, 1);
  t["shutdownC"] = num(S.tempShutdownC, 1);
  t["chipOk"] = M.chipOk;
  if (M.chipOk) t["chipC"] = num(M.chipC, 1);
  t["chipWarnC"] = num(S.chipWarnC, 1);
  t["chipCritC"] = num(S.chipCritC, 1);

  JsonObject am = d["ambient"].to<JsonObject>();
  am["sensor"] = M.lightFound;
  if (M.lightOk) am["lux"] = num(M.lux, 1);
  am["on"] = S.lightOn;
  am["eyePct"] = (int)lroundf(lightK * 100);

  JsonObject r = d["rails"].to<JsonObject>();
  JsonObject r5 = r["5v"].to<JsonObject>();
  r5["on"] = railIsOn(RAIL_5V);
  r5["good"] = railPin(RAIL_5V);
  r5["mv"] = M.mv[MON_5V];
  r5["ma"] = M.ma[MON_5V];
  r5["avgMa"] = (int32_t)M.avgMa[MON_5V];
  r5["warnMa"] = S.i5WarnMa;
  r5["critMa"] = S.i5CritMa;
  JsonObject r12 = r["12v"].to<JsonObject>();
  r12["on"] = railIsOn(RAIL_12V);
  r12["good"] = railIsOn(RAIL_12V) && railPin(RAIL_12V);
  r12["setMv"] = rail12Mv();  // the Rails setting, or a fan speed from an expression
  r12["fanSpeedPct"] = appFanSpeedPct();
  r12["mv"] = M.mv[MON_12V];
  r12["ma"] = M.ma[MON_12V];
  r12["avgMa"] = (int32_t)M.avgMa[MON_12V];
  r12["warnMa"] = S.i12WarnMa;
  r12["critMa"] = S.i12CritMa;
  JsonObject r36 = r["36v"].to<JsonObject>();
  r36["on"] = railIsOn(RAIL_36V);
  r36["good"] = railIsOn(RAIL_36V) && railPin(RAIL_36V);
  r36["setV"] = rail36V();  // 0 = resistor setting (36 V)
  if (rail36Ready()) r36["state"] = LM51261A::stateName(M.boostState);
  // Its input from VBUS (INA3221 channel 3); the output isn't measured.
  r36["inMv"] = M.mv[MON_36IN];
  r36["inMa"] = M.ma[MON_36IN];
  r36["inAvgMa"] = (int32_t)M.avgMa[MON_36IN];
  r36["inW"] = num(M.mv[MON_36IN] * M.avgMa[MON_36IN] / 1e6f, 1);
  r36["warnMa"] = S.i36WarnMa;
  r36["critMa"] = S.i36CritMa;

  JsonArray o = d["outputs"].to<JsonArray>();
  for (int i = 0; i < OUTPUT_COUNT; i++) {
    JsonObject x = o.add<JsonObject>();
    x["id"] = i + 1;
    x["connector"] = OUT_CONN[i];
    x["group"] = i < 4 ? "fans" : "motors";
    x["name"] = S.outName[i];
    x["want"] = (bool)(outWant >> i & 1);
    x["on"] = (bool)(outCmd >> i & 1);
    x["fault"] = (bool)(outLatched >> i & 1);
  }

  JsonObject b = d["blower"].to<JsonObject>();
  b["auto"] = blower.automatic();
  b["dutyPct"] = num(blower.duty(), 0);
  b["rpm"] = blower.rpm();
  b["stalled"] = blower.stalled();
  b["boosting"] = blower.boosting();

  JsonObject p = d["usbPd"].to<JsonObject>();
  p["chip"] = pdReady();
  p["vbusSwitch"] = pdSwitchOn();
  if (M.pdOk) {
    p["attached"] = M.c.attached;
    p["pd"] = M.c.pd;
    p["vbusMv"] = M.c.vbusMv;
    p["contractMv"] = M.c.mv;
    p["contractMa"] = M.c.ma;
    p["contractW"] = num(M.c.mv * (float)M.c.ma / 1e6f, 1);
    if (M.c.pd) p["pdo"] = M.c.pdo.toString();
    p["typeCRpMa"] = M.tc.rpCurrentMa;
    p["polarity"] = M.tc.cc2 ? "CC2" : "CC1";
    p["pdRev"] = M.ps.ourRev ? "3.0" : "2.0";
    p["partnerPd3"] = M.ps.partnerPd3;
    p["maxSourceW"] = num(pd.maxSourcePowerMw() / 1000.0f, 1);
    JsonArray caps = p["sourceCaps"].to<JsonArray>();
    for (int i = 0; i < M.nCaps; i++) {
      JsonObject x = caps.add<JsonObject>();
      x["type"] = pdoTypeName(M.caps[i].type);
      x["minMv"] = M.caps[i].minMv;
      x["maxMv"] = M.caps[i].maxMv;
      x["maxMa"] = M.caps[i].maxMa;
      x["maxMw"] = M.caps[i].maxMw;
      x["text"] = M.caps[i].toString();
    }
  }
  p["requestMv"] = S.pdRequestMv;
  if (pdLast.any) {
    JsonObject r = p["lastRequest"].to<JsonObject>();
    r["mv"] = pdLast.mv;
    r["state"] = pdLast.pending ? "running" : pdLast.ok ? "done" : "failed";
    if (!pdLast.pending && !pdLast.ok) r["error"] = pdLast.msg;
  }

  scriptsStatusJson(d["scripts"].to<JsonObject>());
  problemsStatusJson(d["problems"].to<JsonObject>());

  JsonObject e = d["eyes"].to<JsonObject>();
  e["on"] = S.eyesOn;
  e["brightness"] = S.eyeBrightness;
  e["effect"] = xs::fxName(S.eyeEffect);
  e["speed"] = S.eyeSpeed;
  if (exprEyes) e["expressionEffect"] = xs::fxName(exprLook.fx);  // an expression's look
  JsonArray ec = e["colors"].to<JsonArray>();
  JsonArray el = e["leds"].to<JsonArray>();
  for (int i = 0; i < S.nEyeLeds; i++) {
    ec.add(hexColor(S.eyeColor[i]));
    el.add(S.eyeLeds[i]);
  }
}

void appConfigJson(JsonDocument &d) {
  JsonObject w = d["wifi"].to<JsonObject>();
  w["apSsid"] = apSsid();
  w["apSsidIsDefault"] = S.apSsid[0] == 0;
  w["apPasswordSet"] = strlen(S.apPass) >= 8;
  w["staSsid"] = S.staSsid;
  JsonObject bt = d["ble"].to<JsonObject>();
  bt["on"] = S.bleOn;
  bt["passkeyIsDefault"] = S.blePasskey == DEFAULT_BLE_PASSKEY;
  JsonObject r = d["rails"].to<JsonObject>();
  r["v12Mv"] = S.v12Mv;
  r["v36V"] = S.v36V;
  r["pdRequestMv"] = S.pdRequestMv;
  JsonObject l = d["limits"].to<JsonObject>();
  l["i12WarnMa"] = S.i12WarnMa;
  l["i12CritMa"] = S.i12CritMa;
  l["i5WarnMa"] = S.i5WarnMa;
  l["i5CritMa"] = S.i5CritMa;
  l["i36WarnMa"] = S.i36WarnMa;
  l["i36CritMa"] = S.i36CritMa;
  l["tempWarnC"] = num(S.tempWarnC, 1);
  l["tempCritC"] = num(S.tempCritC, 1);
  l["tempShutdownC"] = num(S.tempShutdownC, 1);
  l["chipWarnC"] = num(S.chipWarnC, 1);
  l["chipCritC"] = num(S.chipCritC, 1);
  JsonObject b = d["blower"].to<JsonObject>();
  b["auto"] = S.blowerAuto;
  b["dutyPct"] = S.blowerDutyPct;
  b["offC"] = num(S.blowerOffC, 1);
  b["startC"] = num(S.blowerStartC, 1);
  b["fullC"] = num(S.blowerFullC, 1);
  b["minPct"] = S.blowerMinPct;
  b["maxPct"] = S.blowerMaxPct;
  b["boostWithMotors"] = S.blowerBoost;
  JsonObject le = d["leds"].to<JsonObject>();
  JsonArray s = le["status"].to<JsonArray>();
  for (int i = 0; i < S.nStatusLeds; i++) s.add(S.statusLeds[i]);
  JsonArray e = le["eyes"].to<JsonArray>();
  for (int i = 0; i < S.nEyeLeds; i++) e.add(S.eyeLeds[i]);
  le["statusBrightness"] = S.statusBrightness;
  JsonObject ey = d["eyes"].to<JsonObject>();
  ey["on"] = S.eyesOn;
  ey["brightness"] = S.eyeBrightness;
  ey["effect"] = xs::fxName(S.eyeEffect);
  ey["speed"] = S.eyeSpeed;
  JsonArray c = ey["colors"].to<JsonArray>();
  for (int i = 0; i < S.nEyeLeds; i++) c.add(hexColor(S.eyeColor[i]));
  JsonObject am = d["ambient"].to<JsonObject>();
  am["on"] = S.lightOn;
  am["statusLeds"] = S.lightStatus;
  am["darkLux"] = S.lightDarkLux;
  am["brightLux"] = S.lightBrightLux;
  am["darkPct"] = S.lightDarkPct;
  JsonObject o = d["outputs"].to<JsonObject>();
  JsonArray n = o["names"].to<JsonArray>();
  for (auto &x : S.outName) n.add(x);
  o["restoreOnBoot"] = S.restoreOnBoot;
}

void appLogJson(JsonDocument &d) {
  JsonArray a = d["log"].to<JsonArray>();
  for (int i = 0; i < logCount; i++) {
    const LogEntry &e = logBuf[(logHead - logCount + i + 40) % 40];
    JsonObject x = a.add<JsonObject>();
    x["ms"] = e.ms;
    x["text"] = e.text;
  }
}

// ---- Applying JSON ------------------------------------------------------------------------------------
// Field readers: they leave the value alone if the field is missing, and
// add to err if it has the wrong type or range.
struct Reader {
  String &err;
  void bad(const char *name, const char *why) {
    if (err.length()) err += "; ";
    err += String(name) + ": " + why;
  }
  template <typename T>
  void num(JsonVariantConst v, const char *name, T &out, double lo, double hi) {
    if (v.isNull()) return;
    if (!v.is<double>()) return bad(name, "must be a number");
    double x = v.as<double>();
    if (x < lo || x > hi)
      return bad(name, ("must be " + String(lo, 0) + ".." + String(hi, 0)).c_str());
    out = (T)x;
  }
  void flag(JsonVariantConst v, const char *name, bool &out) {
    if (v.isNull()) return;
    if (!v.is<bool>()) return bad(name, "must be true or false");
    out = v.as<bool>();
  }
  void text(JsonVariantConst v, const char *name, char *out, size_t size,
            size_t minLen, bool allowEmpty) {
    if (v.isNull()) return;
    if (!v.is<const char *>()) return bad(name, "must be a string");
    const char *s = v.as<const char *>();
    size_t n = strlen(s);
    if (n >= size || (n < minLen && !(allowEmpty && n == 0)))
      return bad(name, ("length must be " + String(minLen) + ".." +
                        String(size - 1))
                           .c_str());
    strlcpy(out, s, size);
  }
  void list(JsonVariantConst v, const char *name, uint8_t *out, uint8_t &n) {
    if (v.isNull()) return;
    if (!v.is<JsonArrayConst>()) return bad(name, "must be a list of numbers");
    JsonArrayConst a = v.as<JsonArrayConst>();
    if (a.size() > MAX_LED_LIST) return bad(name, "too many LEDs");
    uint8_t tmp[MAX_LED_LIST], k = 0;
    for (JsonVariantConst x : a) {
      if (!x.is<int>() || x.as<int>() < 0 || x.as<int>() >= LED_MAX)
        return bad(name, ("pixel numbers are 0.." + String(LED_MAX - 1)).c_str());
      tmp[k++] = x.as<int>();
    }
    memcpy(out, tmp, k);
    n = k;
  }
};

static void readEyes(Reader &rd, JsonVariantConst e, Settings &n) {
  rd.flag(e["on"], "eyes.on", n.eyesOn);
  rd.num(e["brightness"], "eyes.brightness", n.eyeBrightness, 0, 100);
  rd.num(e["speed"], "eyes.speed", n.eyeSpeed, 1, 100);
  JsonVariantConst rnd = e["random"];  // "same" or "each": new random colours
  if (!rnd.isNull()) {
    String how = rnd.is<const char *>() ? rnd.as<String>() : "";
    if (how == "same" || how == "each")
      randomColors(n.eyeColor, how == "each");
    else
      rd.bad("eyes.random", "\"same\" or \"each\"");
  }
  JsonVariantConst fx = e["effect"];
  if (!fx.isNull()) {
    int f = fx.is<const char *>() ? xs::fxFromName(fx.as<const char *>()) : -1;
    if (f < 0)
      rd.bad("eyes.effect", "steady, throb, blink, rainbow, flicker or fire");
    else
      n.eyeEffect = f;
  }
  JsonVariantConst one = e["color"];
  if (!one.isNull()) {
    uint32_t c;
    if (parseColor(one, c))
      for (auto &x : n.eyeColor) x = c;
    else
      rd.bad("eyes.color", "must be \"#rrggbb\"");
  }
  JsonVariantConst many = e["colors"];
  if (!many.isNull()) {
    if (!many.is<JsonArrayConst>()) return rd.bad("eyes.colors", "must be a list");
    int i = 0;
    for (JsonVariantConst x : many.as<JsonArrayConst>()) {
      uint32_t c;
      if (i >= MAX_LED_LIST) break;
      if (!parseColor(x, c)) return rd.bad("eyes.colors", "must be \"#rrggbb\"");
      n.eyeColor[i++] = c;
    }
  }
}

bool appApplyEyes(JsonVariantConst p, String &err) {
  Settings n = S;
  Reader rd{err};
  readEyes(rd, p, n);
  if (err.length()) return false;
  S = n;
  exprEyes = false;  // the user's change wins over an expression's look
  settingsChanged();
  return true;
}

bool appApplyConfig(JsonVariantConst p, String &err, bool &wifiChanged) {
  Settings n = S;
  Reader rd{err};
  wifiChanged = false;
  if (!p.is<JsonObjectConst>()) {
    rd.bad("body", "must be a JSON object");
    return false;
  }

  JsonVariantConst w = p["wifi"];
  rd.text(w["apSsid"], "wifi.apSsid", n.apSsid, sizeof n.apSsid, 1, true);
  rd.text(w["apPassword"], "wifi.apPassword", n.apPass, sizeof n.apPass, 8, false);
  rd.text(w["staSsid"], "wifi.staSsid", n.staSsid, sizeof n.staSsid, 1, true);
  rd.text(w["staPassword"], "wifi.staPassword", n.staPass, sizeof n.staPass, 8, true);
  rd.text(w["otaPassword"], "wifi.otaPassword", n.otaPass, sizeof n.otaPass, 8, false);

  JsonVariantConst bt = p["ble"];
  rd.flag(bt["on"], "ble.on", n.bleOn);
  JsonVariantConst pk = bt["passkey"];  // "123456": exactly 6 digits
  if (!pk.isNull()) {
    const char *k = pk.is<const char *>() ? pk.as<const char *>() : "";
    bool six = strlen(k) == 6;
    for (int i = 0; six && i < 6; i++) six = isdigit((unsigned char)k[i]);
    if (six)
      n.blePasskey = atol(k);
    else
      rd.bad("ble.passkey", "must be 6 digits, as a string");
  }

  JsonVariantConst r = p["rails"];
  rd.num(r["v12Mv"], "rails.v12Mv", n.v12Mv, RAIL_12V_MIN_MV, RAIL_12V_MAX_MV);
  JsonVariantConst v36 = r["v36V"];
  if (!v36.isNull() && v36.as<int>() != 0)
    rd.num(v36, "rails.v36V", n.v36V, RAIL_36V_MIN_V, RAIL_36V_MAX_V);
  else if (!v36.isNull())
    n.v36V = 0;
  JsonVariantConst pdv = r["pdRequestMv"];
  if (!pdv.isNull()) {
    int mv = pdv.as<int>();
    if (mv == 0 || mv == 5000 || mv == 9000 || mv == 12000 || mv == 15000 ||
        mv == 20000)
      n.pdRequestMv = mv;
    else
      rd.bad("rails.pdRequestMv", "0, 5000, 9000, 12000, 15000 or 20000");
  }

  JsonVariantConst l = p["limits"];
  rd.num(l["i12WarnMa"], "limits.i12WarnMa", n.i12WarnMa, 100, I12_MAX_MA);
  rd.num(l["i12CritMa"], "limits.i12CritMa", n.i12CritMa, 100, I12_MAX_MA);
  rd.num(l["i5WarnMa"], "limits.i5WarnMa", n.i5WarnMa, 100, I5_MAX_MA);
  rd.num(l["i5CritMa"], "limits.i5CritMa", n.i5CritMa, 100, I5_MAX_MA);
  rd.num(l["i36WarnMa"], "limits.i36WarnMa", n.i36WarnMa, 100, I36_MAX_MA);
  rd.num(l["i36CritMa"], "limits.i36CritMa", n.i36CritMa, 100, I36_MAX_MA);
  rd.num(l["tempWarnC"], "limits.tempWarnC", n.tempWarnC, TEMP_LIMIT_MIN_C, TEMP_LIMIT_MAX_C);
  rd.num(l["tempCritC"], "limits.tempCritC", n.tempCritC, TEMP_LIMIT_MIN_C, TEMP_LIMIT_MAX_C);
  rd.num(l["tempShutdownC"], "limits.tempShutdownC", n.tempShutdownC, TEMP_LIMIT_MIN_C, TEMP_LIMIT_MAX_C);
  rd.num(l["chipWarnC"], "limits.chipWarnC", n.chipWarnC, CHIP_LIMIT_MIN_C, CHIP_LIMIT_MAX_C);
  rd.num(l["chipCritC"], "limits.chipCritC", n.chipCritC, CHIP_LIMIT_MIN_C, CHIP_LIMIT_MAX_C);
  if (n.i12WarnMa >= n.i12CritMa) rd.bad("limits", "12 V warning must be below critical");
  if (n.i5WarnMa >= n.i5CritMa) rd.bad("limits", "5 V warning must be below critical");
  if (n.i36WarnMa >= n.i36CritMa)
    rd.bad("limits", "36 V input warning must be below critical");
  if (!(n.tempWarnC < n.tempCritC && n.tempCritC <= n.tempShutdownC))
    rd.bad("limits", "temperatures must be warning < critical <= shutdown");
  if (n.chipWarnC >= n.chipCritC)
    rd.bad("limits", "ESP32 chip warning must be below motors off");

  JsonVariantConst b = p["blower"];
  rd.flag(b["auto"], "blower.auto", n.blowerAuto);
  rd.num(b["dutyPct"], "blower.dutyPct", n.blowerDutyPct, 0, 100);
  rd.num(b["offC"], "blower.offC", n.blowerOffC, 0, 100);
  rd.num(b["startC"], "blower.startC", n.blowerStartC, 0, 100);
  rd.num(b["fullC"], "blower.fullC", n.blowerFullC, 0, 100);
  rd.num(b["minPct"], "blower.minPct", n.blowerMinPct, 0, 100);
  rd.num(b["maxPct"], "blower.maxPct", n.blowerMaxPct, 10, 100);
  rd.flag(b["boostWithMotors"], "blower.boostWithMotors", n.blowerBoost);
  if (!(n.blowerOffC <= n.blowerStartC && n.blowerStartC < n.blowerFullC))
    rd.bad("blower", "temperatures must be off <= start < full");
  if (n.blowerMinPct > n.blowerMaxPct) rd.bad("blower", "minPct must be <= maxPct");

  JsonVariantConst le = p["leds"];
  rd.list(le["status"], "leds.status", n.statusLeds, n.nStatusLeds);
  rd.list(le["eyes"], "leds.eyes", n.eyeLeds, n.nEyeLeds);
  rd.num(le["statusBrightness"], "leds.statusBrightness", n.statusBrightness, 0, 100);
  for (int i = 0; i < n.nStatusLeds; i++)
    for (int j = 0; j < n.nEyeLeds; j++)
      if (n.statusLeds[i] == n.eyeLeds[j])
        rd.bad("leds", "a pixel can't be both a status LED and an eye");

  JsonVariantConst am = p["ambient"];
  rd.flag(am["on"], "ambient.on", n.lightOn);
  rd.flag(am["statusLeds"], "ambient.statusLeds", n.lightStatus);
  rd.num(am["darkLux"], "ambient.darkLux", n.lightDarkLux, 1, LIGHT_MAX_LUX - 1);
  rd.num(am["brightLux"], "ambient.brightLux", n.lightBrightLux, 2, LIGHT_MAX_LUX);
  rd.num(am["darkPct"], "ambient.darkPct", n.lightDarkPct, 0, 100);
  if (n.lightDarkLux >= n.lightBrightLux) rd.bad("ambient", "darkLux must be below brightLux");

  if (!p["eyes"].isNull()) {
    readEyes(rd, p["eyes"], n);
    exprEyes = false;
  }

  JsonVariantConst o = p["outputs"];
  rd.flag(o["restoreOnBoot"], "outputs.restoreOnBoot", n.restoreOnBoot);
  JsonVariantConst names = o["names"];
  if (!names.isNull()) {
    if (!names.is<JsonArrayConst>() || names.size() > OUTPUT_COUNT) {
      rd.bad("outputs.names", "must be a list of up to 8 strings");
    } else {
      int i = 0;
      for (JsonVariantConst x : names.as<JsonArrayConst>())
        rd.text(x, "outputs.names", n.outName[i++], sizeof n.outName[0], 1, false);
    }
  }

  if (err.length()) return false;

  // All valid: apply.
  wifiChanged = strcmp(n.apSsid, S.apSsid) || strcmp(n.apPass, S.apPass) ||
                strcmp(n.staSsid, S.staSsid) || strcmp(n.staPass, S.staPass) ||
                strcmp(n.otaPass, S.otaPass);
  bool ble = n.bleOn != S.bleOn || n.blePasskey != S.blePasskey;
  bool rail12 = n.v12Mv != S.v12Mv, rail36 = n.v36V != S.v36V;
  bool limits = memcmp(&n.i12WarnMa, &S.i12WarnMa,
                       (char *)&S.tempShutdownC + sizeof S.tempShutdownC -
                           (char *)&S.i12WarnMa) ||
                n.i36WarnMa != S.i36WarnMa || n.i36CritMa != S.i36CritMa;
  if (n.restoreOnBoot) n.savedOutputs = outWant;
  S = n;
  if (rail12) rail12SetMv(S.v12Mv);
  if (rail36) rail36SetV(S.v36V);
  if (limits) applyLimits();
  applyBlower();
  if (ble) bleSettingsChanged();
  settingsChanged();
  return true;
}

// ---- Text -----------------------------------------------------------------------------------------------
String appFaultText() {
  String s;
  if (!nLatched && !nCurrent) return "no faults or warnings\n";
  for (int i = 0; i < nLatched; i++)
    s += String("  [") + levelName(latched[i].lv) + ", latched] " +
         latched[i].text + "\n";
  for (int i = 0; i < nCurrent; i++)
    s += String("  [") + levelName(current[i].lv) + "] " + current[i].text + "\n";
  return s;
}

String appStatusText() {
  static const char *const led[] = {"green", "yellow", "red", "blinking red"};
  Level lv = appLevel();
  String s = String("Health: ") + levelName(lv) + " (LED " + led[lv] + ")\n";
  s += appFaultText();
  s += "Board temperature: " +
       (M.tempOk ? String(M.tempC, 1) + " C" : String("no reading")) +
       "  (warn " + String(S.tempWarnC, 0) + ", critical " +
       String(S.tempCritC, 0) + ", shutdown " + String(S.tempShutdownC, 0) +
       ")\n";
  s += "ESP32 chip temperature: " +
       (M.chipOk ? String(M.chipC, 1) + " C" : String("no reading")) +
       "  (warn " + String(S.chipWarnC, 0) + ", motors off " +
       String(S.chipCritC, 0) + ")\n";
  s += "5 V:  " + String(railIsOn(RAIL_5V) ? "on " : "off") + "  " +
       volts(M.mv[MON_5V]) + "  " + amps(M.ma[MON_5V]) + "  (warn " +
       amps(S.i5WarnMa) + ", critical " + amps(S.i5CritMa) + ")\n";
  s += "12 V: " + String(railIsOn(RAIL_12V) ? "on " : "off") + "  " +
       volts(M.mv[MON_12V]) + "  " + amps(M.ma[MON_12V]) + "  set " +
       volts(rail12Mv()) + "  (warn " + amps(S.i12WarnMa) + ", critical " +
       amps(S.i12CritMa) + ")\n";
  s += "36 V: " + String(railIsOn(RAIL_36V) ? "on " : "off") + "  set " +
       (rail36V() ? String(rail36V()) + " V" : String("36 V (resistor)")) +
       (rail36Ready() ? String("  ") + LM51261A::stateName(M.boostState) : "") + "\n";
  s += "36 V input (VBUS): " + volts(M.mv[MON_36IN]) + "  " + amps(M.ma[MON_36IN]) +
       "  average " + amps(M.avgMa[MON_36IN]) + "  (warn " + amps(S.i36WarnMa) +
       ", critical " + amps(S.i36CritMa) + ")\n";
  s += "Outputs:\n";
  for (int i = 0; i < OUTPUT_COUNT; i++)
    s += String("  ") + (i + 1) + " " + OUT_CONN[i] + " " + S.outName[i] +
         ": " + (outCmd >> i & 1 ? "ON" : outWant >> i & 1 ? "waiting" : "off") +
         (outLatched >> i & 1 ? "  FAULT" : "") + "\n";
  s += "Blower: " + String(blower.duty(), 0) + " %, " + blower.rpm() + " rpm, " +
       (blower.automatic() ? "auto" : "manual") +
       (blower.stalled() ? ", STALLED" : "") + "\n";
  s += "Eyes: " + String(S.eyesOn ? "on" : "off") + ", " + S.eyeBrightness +
       " %, " + xs::fxName(S.eyeEffect) + " at speed " + S.eyeSpeed +
       (exprEyes ? String(" (expression: ") + xs::fxName(exprLook.fx) + ")" : String("")) +
       ", pixels";
  for (int i = 0; i < S.nEyeLeds; i++)
    s += " " + String(S.eyeLeds[i]) + "=" + hexColor(S.eyeColor[i]);
  s += "\nAmbient light: " + appLightText() + (S.lightOn ? "" : ", dimming off") + "\n";
  return s;
}

String appPdText() {
  if (!pdReady()) return "USB-PD controller not answering\n";
  if (!M.pdOk) return "no PD data\n";
  String s = "VBUS " + volts(M.c.vbusMv) + ", switch " +
             (pdSwitchOn() ? "on" : "off") + ", " +
             (!M.c.attached ? "no source"
              : M.c.pd      ? "PD contract"
                            : "Type-C only") +
             "\n";
  if (M.c.pd)
    s += "Contract: " + volts(M.c.mv) + " " + amps(M.c.ma) + " (" +
         String(M.c.mv * (float)M.c.ma / 1e6f, 1) + " W), " +
         M.c.pdo.toString() + "\n";
  else if (M.c.attached)
    s += "Type-C current: " + amps(M.tc.rpCurrentMa) + "\n";
  s += String("PD rev ") + (M.ps.ourRev ? "3.0" : "2.0") + ", partner " +
       (M.ps.partnerPd3 ? "PD 3.0" : "PD 2.0") + ", plug " +
       (M.tc.cc2 ? "CC2" : "CC1") + "\n";
  for (int i = 0; i < M.nCaps; i++)
    s += "  PDO " + String(i + 1) + ": " + M.caps[i].toString() + "\n";
  if (!M.nCaps) s += "  (no source PDOs seen yet)\n";
  s += "Requested at power-up: " +
       (S.pdRequestMv ? volts(S.pdRequestMv) : String("SW101 setting")) + "\n";
  return s;
}

String appLogText(int last) {
  String s;
  int n = min(last, logCount);
  for (int i = logCount - n; i < logCount; i++) {
    const LogEntry &e = logBuf[(logHead - logCount + i + 40) % 40];
    char t[16];
    snprintf(t, sizeof t, "%7lu.%01lu ", (unsigned long)(e.ms / 1000),
             (unsigned long)(e.ms % 1000 / 100));
    s += String(t) + e.text + "\n";
  }
  return s;
}
