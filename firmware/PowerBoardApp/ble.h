// PowerBoardApp - the JSON API over Bluetooth LE (Web Bluetooth, apps)
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

void bleBegin();            // after webBegin(); starts the "ble" task
void bleSettingsChanged();  // S.bleOn or S.blePasskey changed: apply soon
void bleForgetAll();        // forget every paired phone, soon
void bleJson(JsonObject o);  // under the AppLock
String bleText();            // console status line
