// PowerBoardApp - hardware layer for the Power-5v-12v-24v-small board
//
// Everything runs from loop() (one task), so there is no locking here.
#pragma once
#include <Arduino.h>
#if !defined(ARDUINO_ESP32S3_POWER_SMALL)
#error "Select the board ESP32S3 Power Small 5V/12V/36V (esp32s3-power-small)"
#endif
#include <CYPD3177.h>
#include <DRV81646.h>
#include <FanControl.h>
#include <LM51261A.h>
using namespace cypd;  // Contract, Pdo, TypeCStatus, ...

// ---- Rails --------------------------------------------------------------------------
enum Rail : uint8_t { RAIL_5V, RAIL_12V, RAIL_36V, RAIL_COUNT };
extern const char *const RAIL_NAMES[RAIL_COUNT];  // "5v", "12v", "36v"

void boardBegin();  // rails to a safe state: 5 V on, 12 V and 36 V off
// Switch a rail. 12 V: wakes the TPS55289, sets the voltage, the current
// limit and the output on. 36 V: enables the LM51261A and sets its VOUT.
// Returns false if the converter did not answer (the rail is then off).
bool railSet(Rail r, bool on);
bool railIsOn(Rail r);
uint32_t railOnSinceMs(Rail r);  // millis() when it was switched on
// PG_5V high = good; PG_12 (TPS55289 FB/INT) and nFAULT_36 low = fault.
bool railPin(Rail r);

// 12 V setting in mV (RAIL_12V_MIN_MV..RAIL_12V_MAX_MV), applied at once.
bool rail12SetMv(uint32_t mv);
uint32_t rail12Mv();
int rail12Status();  // TPS55289 STATUS bits (TPS55289::ST_*), -1 = no answer

// 36 V setting in volts (RAIL_36V_MIN_V..RAIL_36V_MAX_V), 0 = ATRK resistor.
bool rail36SetV(uint8_t v);
uint8_t rail36V();
extern LM51261A boost;  // status(), state(), clearFaults() while on

// ---- INA3221 current monitor (U302) -------------------------------------------------
// Channel 1: +12V across R313. Channel 2: +5V across R609. Channel 3: the
// 36 V converter's input across R402; its voltage is VBUS (after R402).
enum MonCh : uint8_t { MON_12V, MON_5V, MON_36IN, MON_COUNT };
// Warning and critical limits in mA, one per channel.
bool monBegin(const uint32_t warnMa[MON_COUNT], const uint32_t critMa[MON_COUNT]);
bool monSetLimits(const uint32_t warnMa[MON_COUNT], const uint32_t critMa[MON_COUNT]);
bool monRead(MonCh ch, uint32_t &mv, int32_t &ma);
// Limit flags since the last read (reading clears them), -1 = no answer.
#define MON_CRIT(ch) (0x200 >> (ch))  // one conversion over critical
#define MON_WARN(ch) (0x020 >> (ch))  // average over warning
int monFlags();

// ---- TMP102 (U209) ----------------------------------------------------------------
bool tempRead(float &celsius);
// ALERT (GPIO9) goes low at highC and back high below lowC.
bool tempSetAlert(float highC, float lowC);
bool tempAlertActive();

// ---- VEML7700 ambient light sensor (light sensor board on J202, optional) ------------
// lightBegin(): true if a VEML7700 answers (ID 0xC481); it is then set up and
// starts measuring. lightRead(): 1 = lux read, 0 = no reading yet (just set
// up, or set up again after its power was cut), -1 = no answer.
bool lightBegin();
int lightRead(float &lux);

// ---- ESP32-S3 chip temperature (its own sensor) -------------------------------------
// The chip itself, not the air: it reads warmer than the board. Installs the
// ESP-IDF driver on the first call (range CHIP_RANGE_MIN_C..MAX_C); false if
// the driver can't be installed or read.
bool chipTempRead(float &celsius);

// ---- DRV81646 x2: outputs J501..J508 ------------------------------------------------
// Bit c of a mask = J(501 + c). Bits 0-3 on U501 (VM1 = 12 V), 4-7 on U502.
extern DRV81646 drv;
// Both refuse (false, no SPI clock) unless driversPowered().
bool outputsWrite(uint8_t mask, DRV81646::Status *st = nullptr);
bool outputsRead(DRV81646::Status &st);
// 12 V is on and +12V (VM1) measures DRV_VM_MIN_MV or more: the chain may
// be used. Reads the INA3221 if the last reading is older than 150 ms.
bool driversPowered();
// A fault pin fired since the last call (DRV81646 nFAULT and the INA3221
// alerts on GPIO16, TPS55289 FB/INT, LM51261A nFAULT, 5 V power good).
// Clears the flags.
bool faultsPending();
// Sleep up to ms, or until a fault pin or the PD controller interrupts.
// Loop task only.
void boardWaitEvent(uint32_t ms);
// At boot: 12 V on briefly to reach U502 through U501 and switch every
// output off. Returns "" when done, else what went wrong.
String boardClearDrivers();

// ---- USB-PD sink (U102, CYPD3177) ------------------------------------------------------
extern CYPD3177 pd;
bool pdBegin();  // true if the chip answers
bool pdReady();
void pdPoll();       // handle queued PD events
bool pdSwitchOn();   // NX20P5090 ACK low = VBUS switch on
void pdOnEvent(void (*fn)(const char *text));

// ---- Case blower (J602) -----------------------------------------------------------------
extern PwmFan blower;

// ---- WS2812 chain on GPIO46 -------------------------------------------------------------
// rgb[i] = 0xRRGGBB of pixel i. Sends n pixels (D201 is pixel 0).
void ledsShow(const uint32_t *rgb, int n);

// ---- Misc ---------------------------------------------------------------------------------
bool bootButtonDown();  // SW202 (BOOT, ~INT)
// J205 buttons 1..BUTTON_COUNT (GPIO3-6 to GND): pressed now, not debounced.
bool buttonDown(int button);
