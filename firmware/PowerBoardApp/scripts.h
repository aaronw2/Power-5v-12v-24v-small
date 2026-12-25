// PowerBoardApp - expressions: scripts started by the J205 buttons, the web
// page, the phone apps or the console. The language is in script_lang.h;
// README.md describes it.
//
// Everything here runs under an AppLock, except scriptsSaveIfDirty().
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

void scriptsBegin();  // setup(), before safetyBegin(): mounts the FAT partition
void scriptsLoop();   // from appLoop(): buttons, and the running expressions
// Web task, without the lock: writes the file after a change.
void scriptsSaveIfDirty();

// Stop every running expression: what each switched on goes off, and the
// eyes go back to their settings. Faults, All off, emergency stop and
// firmware updates call this.
void scriptsStopAll(const char *why);

// "" = done, else the reason. id: 1..SCRIPT_MAX.
// Save a new (id 0: set to the new id) or changed expression. button: 0 =
// none, 1..BUTTON_COUNT.
String scriptSave(int &id, const String &name, int button, const String &text);
String scriptCheck(const String &text);  // parse only: "" or "line N: ..."
String scriptDelete(int id);
// Like pressing its button: starts it, or if it runs, a press for "wait
// press". hold: it stays held until scriptRelease() (or its time limit).
String scriptRun(int id, bool hold, const char *by);
String scriptRelease(int id);
void scriptsReleaseBy(const char *by);  // every run started by "by"
String scriptStop(int id);  // 0 = all

void scriptsJson(JsonDocument &d);     // GET /api/v1/scripts
void scriptsStatusJson(JsonObject o);  // "scripts" in the status
String scriptsText();                  // console list
String scriptText(int id);             // console: one script, "" if none
bool scriptExists(int id);
String scriptName(int id);
int scriptButton(int id);
