// PowerBoardApp - the controller: outputs, rails, protection, status LED,
// eyes, USB-PD, event log, and the JSON shared by the web page, the phone
// apps and the console.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "board.h"

// Health, worst first wins. The status LED shows it:
//   OK green, WARN yellow, FAIL red, SHORT blinking red.
enum Level : uint8_t { LV_OK, LV_WARN, LV_FAIL, LV_SHORT };
const char *levelName(Level l);  // "ok", "warn", "fail", "short"
Level appLevel();

void appBegin();  // after settingsLoad() and boardBegin()
void appLoop();   // call often from loop(), holding an AppLock

// The web task and loop() share the state behind every app*() call: hold an
// AppLock around each use (recursive). The web task must not hold it while
// sending a reply, so a slow client never holds up the protection.
struct AppLock {
  AppLock();
  ~AppLock();
  AppLock(const AppLock &) = delete;
  AppLock &operator=(const AppLock &) = delete;
};

// ---- Commands (web, JSON API, console). "" = done, else the reason. ----
String appSetOutput(int index, bool on);  // index 0..7 = J501..J508
String appSetGroup(const String &group, bool on);  // fans, motors, all
String appSetRail(Rail r, bool on);
String appSet12Mv(uint32_t mv);
String appSet36V(int volts);  // 0 = ATRK resistor
String appAllOff();
void appClearFaults();
// 0 = back to the SW101 setting. Blocks for up to about 6 s: loop task only.
String appPdRequest(uint32_t mv, bool save);
// Web task: checks the request and leaves it to loop(); the result shows in
// the status (usbPd.lastRequest) and the log.
String appPdRequestLater(uint32_t mv, bool save);
void appOtaStarting();  // everything off, LED cyan
void appOtaFinished();  // upload failed: back to normal
void appEmergencyStop();  // everything off and held until faults are cleared
bool appSelfTestOk();   // sensors answer, monitor running (firmware trial)

uint8_t appOutputsWanted();
uint8_t appOutputsOn();

// ---- For the expressions (scripts.cpp) ----
namespace xs {
struct Eyes;
}
// An output switched by an expression: no log line, never restored at
// power-up. "" = done.
String appScriptOutput(int index, bool on);
// Fan speed = the 12 V rail voltage in percent of 12 V (50-100), for all
// fan groups. Not saved.
String appScriptFanSpeed(int pct);
int appFanSpeedPct();
// An expression's look for the eyes; nullptr = back to the settings.
void appScriptEyes(const xs::Eyes *look);

// ---- Event log ----
void appLog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void appSetLogSink(void (*fn)(const char *line));  // console echo

// ---- JSON ----
void appInfoJson(JsonDocument &doc);
void appStatusJson(JsonDocument &doc);
void appConfigJson(JsonDocument &doc);  // passwords are not included
void appLogJson(JsonDocument &doc);
// Validate and apply a partial configuration. Nothing is changed if any
// field is wrong; errors lists them. wifiChanged: restart Wi-Fi to apply.
bool appApplyConfig(JsonVariantConst patch, String &errors, bool &wifiChanged);
// Eyes only: {"on", "brightness", "color", "colors"}.
bool appApplyEyes(JsonVariantConst patch, String &errors);

// ---- Text for the console ----
String appStatusText();
String appPdText();
String appLogText(int last = 20);
String appFaultText();
// Ambient light: "12.3 lx, eyes at 64 % of their light", "no light sensor on J202"
String appLightText();
