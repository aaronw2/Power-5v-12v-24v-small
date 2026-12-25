// PowerBoardApp - Wi-Fi access point, web page, JSON API, firmware upload
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

// Starts Wi-Fi, the web server and the Arduino IDE network port, and the
// "web" task that serves them (not loop()). After appBegin().
void webBegin();
void webRestartWifi();      // apply new Wi-Fi settings (after the reply)
void webJson(JsonObject o); // network details; hold an AppLock
String webText();           // hold an AppLock
