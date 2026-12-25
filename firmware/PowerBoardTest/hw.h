// PowerBoardTest - hardware access for the Power-5v-12v-24v-small board
#pragma once
#include <Arduino.h>
#if !defined(ARDUINO_ESP32S3_POWER_SMALL)
#error "Select the board ESP32S3 Power Small 5V/12V/36V (esp32s3-power-small)"
#endif
#include <CYPD3177.h>
#include <DRV81646.h>
#include <LM51261A.h>
using namespace cypd;  // Contract, Pdo, Event, EVT_* ...

// ---- Power rails ------------------------------------------------------------
enum Rail : uint8_t { RAIL_5V, RAIL_12V, RAIL_36V, RAIL_COUNT };
struct RailInfo {
  const char *name;
  uint8_t enPin;
  uint8_t goodPin;  // PG_5V (high = good); PG_12 and PG_36 are the fault
                    // outputs of the TPS55289 and LM51261A (high = OK)
};
extern const RailInfo RAILS[RAIL_COUNT];

void hwBegin();
void railSet(Rail r, bool on);
bool railEnabled(Rail r);
bool railGood(Rail r);  // 5V and 12V: also checks the measured voltage
bool railWait(Rail r, bool wantGood, uint32_t timeoutMs);  // true if reached
void safeState();  // 12V/36V off, all motor outputs off, J204 low, 5V on
// The DRV81646 chain may be clocked: 12V on and +12V (VM1) measured at
// DRV_VM_MIN_MV or more. Every drv call checks this first.
bool driversPowered();

// ---- Status LED (WS2812 on GPIO46, powered from +5V) ------------------------
void ledSet(uint32_t rgb);  // 0xRRGGBB
uint32_t ledGet();
void ledRefresh();  // resend (needed after +5V returns)

// ---- I2C devices ------------------------------------------------------------
// LM51261A: CFG = 0 ohm -> level 1 -> 0x60. Only answers while EN_36V is high.
#define I2C_ADDR_LM51261A LM51261A::DEFAULT_ADDRESS
int i2cScan(uint8_t *found, int maxFound);
bool i2cPresent(uint8_t addr);
bool tmp102Read(float &celsius);
// The ESP32-S3's own sensor: the chip itself, warmer than the board.
bool chipTempRead(float &celsius);

// I2C is shared by the test task, the web server and the serial console.
// Hold an I2CGuard around every call to pd or boost.
void i2cLock();
void i2cUnlock();
struct I2CGuard {
  I2CGuard() { i2cLock(); }
  ~I2CGuard() { i2cUnlock(); }
};

// USB-PD sink controller U102 (HPI_INT on GPIO_PD_INT).
extern CYPD3177 pd;
bool pdStart();     // pd.begin() if not yet done; true if the chip answers
void pdPoll();      // handle queued PD events (call from loop())
bool pdSwitchOn();  // NX20P5090 ACK low = VBUS switch on
// Ask the charger for this fixed voltage, or for the SW101 setting if mv = 0.
// Turns the motor outputs and all rails off first, then 5V back on. 12V and 36V
// stay off. Returns true if the new contract is in place; msg says what
// happened.
bool pdRequestVoltage(uint32_t mv, String &msg);

// 36V boost U401. railSet(RAIL_36V, ...) goes through boost.enable(), which
// also writes back any setting changed with the boost serial command.
extern LM51261A boost;
#define BOOST_MAX_VOLTS 36  // highest VOUT the serial command allows

// ---- DRV81646 x2 (SPI daisy chain, bit-banged) ------------------------------
// Device 0 = U501 (OUT1..4 = J501..J504), device 1 = U502 (J505..J508), so
// channel c = J(501 + c). VM1/VM2 come from the 12V and 36V rails: the chain
// only answers while they are up.
extern DRV81646 drv;

// ---- Misc I/O ---------------------------------------------------------------
extern const uint8_t BUTTON_PINS[4];  // J205 pins 2..5
bool buttonDown(int i);
bool bootDown();
extern const uint8_t J204_PINS[4];  // J204 pins 2..5 (5V via NTS0104)
void j204Write(int i, bool v);
