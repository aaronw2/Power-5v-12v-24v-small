// PowerBoardApp - settings kept in flash
#include "settings.h"
#include <Preferences.h>
#include <WiFi.h>

Settings S;
static uint32_t dirtySince;  // 0 = nothing to save

static void lightDefaults(Settings &s) {
  s.lightOn = LIGHT_DEFAULT_ON;
  s.lightStatus = true;
  s.lightDarkPct = LIGHT_DARK_PCT;
  s.lightDarkLux = LIGHT_DARK_LUX;
  s.lightBrightLux = LIGHT_BRIGHT_LUX;
}

void settingsDefaults(Settings &s) {
  memset(&s, 0, sizeof s);
  s.version = SETTINGS_VERSION;
  strlcpy(s.apPass, DEFAULT_AP_PASSWORD, sizeof s.apPass);
  strlcpy(s.otaPass, DEFAULT_OTA_PASSWORD, sizeof s.otaPass);
  s.v12Mv = RAIL_12V_DEFAULT_MV;
  s.v36V = RAIL_36V_DEFAULT_V;
  s.pdRequestMv = 0;
  s.i12WarnMa = I12_WARN_MA;
  s.i12CritMa = I12_CRIT_MA;
  s.i5WarnMa = I5_WARN_MA;
  s.i5CritMa = I5_CRIT_MA;
  s.tempWarnC = TEMP_WARN_C;
  s.tempCritC = TEMP_CRIT_C;
  s.tempShutdownC = TEMP_SHUTDOWN_C;
  s.blowerAuto = true;
  s.blowerDutyPct = 60;
  s.blowerOffC = BLOWER_OFF_C;
  s.blowerStartC = BLOWER_START_C;
  s.blowerFullC = BLOWER_FULL_C;
  s.blowerMinPct = BLOWER_MIN_PCT;
  s.blowerMaxPct = BLOWER_MAX_PCT;
  s.blowerBoost = true;
  const uint8_t st[] = DEFAULT_STATUS_LEDS, eye[] = DEFAULT_EYE_LEDS;
  s.nStatusLeds = sizeof st;
  memcpy(s.statusLeds, st, sizeof st);
  s.nEyeLeds = sizeof eye;
  memcpy(s.eyeLeds, eye, sizeof eye);
  s.statusBrightness = DEFAULT_STATUS_BRIGHTNESS;
  s.eyesOn = true;
  s.eyeBrightness = DEFAULT_EYE_BRIGHTNESS;
  for (auto &c : s.eyeColor) c = DEFAULT_EYE_COLOR;
  for (int i = 0; i < OUTPUT_COUNT; i++)
    snprintf(s.outName[i], sizeof s.outName[i], "%s %d",
             i < 4 ? "Fans" : "Motor", i % 4 + 1);
  s.restoreOnBoot = false;
  s.eyeEffect = DEFAULT_EYE_EFFECT;
  s.eyeSpeed = DEFAULT_EYE_SPEED;
  s.bleOn = BLE_DEFAULT_ON;
  s.blePasskey = DEFAULT_BLE_PASSKEY;
  s.i36WarnMa = I36_WARN_MA;
  s.i36CritMa = I36_CRIT_MA;
  s.chipWarnC = CHIP_WARN_C;
  s.chipCritC = CHIP_CRIT_C;
  lightDefaults(s);
}

void settingsLoad() {
  Preferences p;
  bool ok = false;
  if (p.begin("pwrapp", true)) {
    // Newer versions only add fields at the end: an older copy is read over
    // the defaults, and its fields are kept.
    size_t len = p.getBytesLength("s");
    settingsDefaults(S);
    ok = len >= offsetof(Settings, eyeEffect) && len <= sizeof S &&
         p.getBytes("s", &S, len) == len && S.version >= 1 &&
         S.version <= SETTINGS_VERSION;
    if (ok && S.version < 2) {  // the bytes after savedOutputs were padding
      S.eyeEffect = DEFAULT_EYE_EFFECT;
      S.eyeSpeed = DEFAULT_EYE_SPEED;
    }
    if (ok && S.version < 3) {  // the byte after eyeSpeed was padding
      S.bleOn = BLE_DEFAULT_ON;
      S.blePasskey = DEFAULT_BLE_PASSKEY;
    }
    if (ok && S.version < 4) {  // nothing was stored after blePasskey
      S.i36WarnMa = I36_WARN_MA;
      S.i36CritMa = I36_CRIT_MA;
    }
    if (ok && S.version < 5) {  // nothing was stored after i36CritMa
      S.chipWarnC = CHIP_WARN_C;
      S.chipCritC = CHIP_CRIT_C;
    }
    if (ok && S.version < 6) lightDefaults(S);  // nothing after chipCritC
    S.version = SETTINGS_VERSION;
    p.end();
  }
  if (!ok) settingsDefaults(S);
  // Strings must end inside their arrays even if flash was damaged.
  S.apSsid[sizeof S.apSsid - 1] = S.apPass[sizeof S.apPass - 1] = 0;
  S.staSsid[sizeof S.staSsid - 1] = S.staPass[sizeof S.staPass - 1] = 0;
  S.otaPass[sizeof S.otaPass - 1] = 0;
  for (auto &n : S.outName) n[sizeof n - 1] = 0;
  if (S.nStatusLeds > MAX_LED_LIST) S.nStatusLeds = 1;
  if (S.nEyeLeds > MAX_LED_LIST) S.nEyeLeds = 0;
  if (S.eyeEffect > 5) S.eyeEffect = DEFAULT_EYE_EFFECT;
  if (S.eyeSpeed < 1 || S.eyeSpeed > 100) S.eyeSpeed = DEFAULT_EYE_SPEED;
  if (S.blePasskey > 999999) S.blePasskey = DEFAULT_BLE_PASSKEY;
  if (S.i36CritMa > I36_MAX_MA || S.i36WarnMa >= S.i36CritMa) {
    S.i36WarnMa = I36_WARN_MA;
    S.i36CritMa = I36_CRIT_MA;
  }
  // !(a <= b) also catches NaN from damaged flash.
  if (!(S.chipWarnC >= CHIP_LIMIT_MIN_C && S.chipWarnC < S.chipCritC &&
        S.chipCritC <= CHIP_LIMIT_MAX_C)) {
    S.chipWarnC = CHIP_WARN_C;
    S.chipCritC = CHIP_CRIT_C;
  }
  if (S.lightDarkPct > 100 || S.lightDarkLux < 1 ||
      S.lightDarkLux >= S.lightBrightLux || S.lightBrightLux > LIGHT_MAX_LUX)
    lightDefaults(S);
}

void settingsSaveNow() {
  Preferences p;
  if (p.begin("pwrapp", false)) {
    p.putBytes("s", &S, sizeof S);
    p.end();
  }
  dirtySince = 0;
}

void settingsChanged() {
  dirtySince = millis() | 1;
}

void settingsLoop() {
  if (dirtySince && millis() - dirtySince > SETTINGS_SAVE_MS) settingsSaveNow();
}

void settingsFactoryReset() {
  settingsDefaults(S);
  settingsSaveNow();
}

String defaultApSsid() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char name[32];
  snprintf(name, sizeof name, "%s%02X%02X", AP_PREFIX, mac[4], mac[5]);
  return name;
}

String apSsid() {
  return S.apSsid[0] ? String(S.apSsid) : defaultApSsid();
}
