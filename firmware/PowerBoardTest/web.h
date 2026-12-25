// PowerBoardTest - Wi-Fi, web page, OTA
#pragma once
#include <Arduino.h>

void netBegin();
void netLoop();
void netSaveCredentials(const String &ssid, const String &pass);
String netDescription();
