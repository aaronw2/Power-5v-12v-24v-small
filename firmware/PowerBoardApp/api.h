// PowerBoardApp - the JSON API (v1), the same for Wi-Fi (web.cpp) and
// Bluetooth (ble.cpp). The calls are described in README.md.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

// path: the part after "/api/v1/", e.g. "status" or "scripts/run".
// body: the POST body (null for GET). fwAuthed: the caller checked the
// update password (only asked for where apiNeedsUpdatePassword() says).
// by: who asks, for expressions and the log ("web page or app",
// "Bluetooth"). Returns an HTTP status code; out holds the JSON reply.
// Takes the AppLock itself, only while it calls the app.
int apiCall(bool post, const String &path, JsonVariantConst body,
            bool fwAuthed, const char *by, JsonDocument &out);
bool apiNeedsUpdatePassword(bool post, const String &path);
