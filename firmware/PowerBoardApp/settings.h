// PowerBoardApp - settings kept in flash (Preferences, namespace "pwrapp")
#pragma once
#include <Arduino.h>
#include "config.h"

#define SETTINGS_VERSION 6  // 2: eye effect and speed; 3: Bluetooth; 4: 36 V input;
                            // 5: ESP32 chip temperature; 6: ambient light
#define MAX_LED_LIST 4  // up to 4 status LEDs and 4 eye LEDs

struct Settings {
  uint16_t version;

  // Wi-Fi. An empty apSsid means the default name (AP_PREFIX + MAC).
  char apSsid[33];
  char apPass[64];
  char staSsid[33];  // optional: also join this network
  char staPass[64];
  char otaPass[33];

  // Rails
  uint16_t v12Mv;  // RAIL_12V_MIN_MV..RAIL_12V_MAX_MV
  uint8_t v36V;    // 0 = ATRK resistor, else RAIL_36V_MIN_V..RAIL_36V_MAX_V
  uint16_t pdRequestMv;  // 0 = SW101 setting, else 5000/9000/12000/15000/20000

  // Limits
  uint16_t i12WarnMa, i12CritMa, i5WarnMa, i5CritMa;
  float tempWarnC, tempCritC, tempShutdownC;

  // Case blower
  bool blowerAuto;
  uint8_t blowerDutyPct;  // manual duty
  float blowerOffC, blowerStartC, blowerFullC;
  uint8_t blowerMinPct, blowerMaxPct;
  bool blowerBoost;  // full speed for BLOWER_BOOST_MS when motors start

  // LEDs. Pixel indices on the GPIO46 chain; D201 is pixel 0.
  uint8_t statusLeds[MAX_LED_LIST], nStatusLeds;
  uint8_t eyeLeds[MAX_LED_LIST], nEyeLeds;
  uint8_t statusBrightness;  // percent
  bool eyesOn;
  uint8_t eyeBrightness;  // percent
  uint32_t eyeColor[MAX_LED_LIST];  // 0xRRGGBB, one per eye LED

  // Outputs
  char outName[OUTPUT_COUNT][20];
  bool restoreOnBoot;  // switch the last wanted outputs back on at power-up
  uint8_t savedOutputs;

  // Version 2
  uint8_t eyeEffect;  // xs::FX_STEADY..FX_FIRE
  uint8_t eyeSpeed;   // 1-100

  // Version 3
  bool bleOn;
  uint32_t blePasskey;  // 0..999999, shown as 6 digits

  // Version 4: 36 V converter input current (INA3221 channel 3)
  uint16_t i36WarnMa, i36CritMa;

  // Version 5: the ESP32-S3's own temperature sensor
  float chipWarnC, chipCritC;

  // Version 6: dimming in low light (light sensor board on J202)
  bool lightOn;               // dim when a sensor is plugged in
  bool lightStatus;           // the status LEDs dim too
  uint8_t lightDarkPct;       // eye light at or below lightDarkLux, % of theirs
  uint16_t lightDarkLux;      // 1..LIGHT_MAX_LUX - 1
  uint16_t lightBrightLux;    // above lightDarkLux, up to LIGHT_MAX_LUX
};

extern Settings S;

void settingsDefaults(Settings &s);
void settingsLoad();       // defaults if nothing valid is stored
void settingsChanged();    // save SETTINGS_SAVE_MS after the last change
void settingsSaveNow();
void settingsLoop();       // does the delayed save
void settingsFactoryReset();  // defaults, saved

String defaultApSsid();
String apSsid();  // S.apSsid or the default
