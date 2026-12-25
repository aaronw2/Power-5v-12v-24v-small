// PowerBoardTest - 12 V converter U301 (TPS55289-Q1) and current monitor U302
// (INA3221)
#pragma once
#include <Arduino.h>

// ---- U301: 12 V converter ---------------------------------------------------
// EN_12V only wakes the chip and resets its registers. The output stays off
// until buckStart() has set the voltage, the current limit and the OE bit.
void buckBegin();  // once, after Wire.begin(); EN_12V keeps its level
bool buckStart();  // EN_12V high, output on; false if the chip doesn't answer
void buckStop();   // output off, EN_12V low
// Output voltage in mV, RAIL_12V_MIN_MV..RAIL_12V_MAX_MV. Applied at once if
// the output is on, and kept for the next buckStart().
bool buckSetMv(uint32_t mv);
uint32_t buckMv();  // the setting, not a measurement
bool buckRunning();

// ---- U302: current monitor --------------------------------------------------
// Channel 0 = 12 V (across R313), channel 1 = 5 V (across R609), channel 2 =
// the 36 V converter's input from VBUS (across R402; its voltage is VBUS).
// Over its limits, U302 pulls ~PWR_SW_FAULT low, like the DRV81646.
enum { MON_12V, MON_5V, MON_36IN, MON_COUNT };
bool monBegin();  // sets the limits below; false if the chip doesn't answer
bool monRead(int ch, uint32_t &mv, int32_t &ma);
// Limit flags since the last read (reading clears them), -1 if no answer.
#define MON_CRIT(ch) (0x200 >> (ch))  // one conversion over the critical limit
#define MON_WARN(ch) (0x020 >> (ch))  // average over the warning limit
int monFlags();

// Reads and clears the flags of both chips. Empty if there was no fault.
String powerFaults();
String monText(int ch);  // "12.01 V, 0.35 A"
