// PowerBoardApp - watchdogs and the RTC co-processor (ULP) safety monitor
//
// Three layers, each one independent of the one before:
//  1. Task watchdog (SAFETY_WDT_MS): if loop() stops, its interrupt sends
//     "all outputs off" to the DRV81646 chain, switches 36 V, 12 V and 5 V
//     off and holds them off, then the chip resets.
//  2. ULP monitor (runs on the RTC co-processor every SAFETY_ULP_MS): if the
//     main program's heartbeat stops for SAFETY_HEARTBEAT_MS, or the TMP102
//     ALERT pin shows the shutdown temperature, it does the same on its own.
//     It keeps running through a crash or reset.
//  3. RTC watchdog (SAFETY_RWDT_MS): resets the whole chip if the program
//     and the task watchdog both stop.
// After any of these, the board boots with every output off and the status
// LED red until the faults are cleared.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "safety_ll.h"  // SAFETY_TRIP_*

#define SAFETY_WDT_MS 5000         // task watchdog (longest step: PD request)
#define SAFETY_ULP_MS 100          // ULP check period
#define SAFETY_HEARTBEAT_MS 1500   // ULP: loop() silent this long = trip
#define SAFETY_HOT_READINGS 3      // ULP: ALERT low this many times = trip
#define SAFETY_RWDT_MS 10000       // RTC watchdog, approximate

void safetyEarly();   // first thing in setup(): stop the ULP, read why we reset
void safetyBegin();   // after boardBegin(): start the three watchdogs
void safetyLoop();    // every loop(): heartbeat
// Long operations in the loop task call this between steps (PD requests).
// Does nothing when called from another task.
void safetyFeedAll();
// The next ms may pass without a heartbeat (a known blocking step).
void safetyGraceMs(uint32_t ms);

// A trip that happened while running: the ULP cut the power. 0 = none.
uint16_t safetyTrip();
const char *safetyTripName(uint16_t trip);
// Give the rails back after a trip (the caller has set them off).
void safetyClear();
// Emergency stop: rails off and held, as a watchdog would (switch the
// outputs off through SPI first).
void safetyEmergencyStop();
// +12V is up, so the DRV81646 chain may be clocked (board.cpp keeps this
// current). The ULP and the watchdog interrupt skip their frame without it.
void safetyDriversPowered(bool on);

// What happened before this boot.
const char *safetyResetReason();  // "power-on", "watchdog", "crash", ...
uint16_t safetyBootTrip();        // trip recorded before the reset
bool safetyBootUnclean();         // watchdog, crash or trip: don't restore

bool safetyUlpRunning();
void safetyJson(JsonObject o);
String safetyText();
