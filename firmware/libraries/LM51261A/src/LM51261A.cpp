// LM51261A - Arduino driver for the TI LM51261A-Q1. MIT licence.
#include "LM51261A.h"

#ifndef IRAM_ATTR
#define IRAM_ATTR
#endif

#if !defined(ESP32) && !defined(ESP8266)
// Cores without attachInterruptArg(): two fixed trampolines, each slot holds
// one driver instance.
static LM51261A *isrSlot[2];
static void isr0() {
  if (isrSlot[0]) isrSlot[0]->isrEntry();
}
static void isr1() {
  if (isrSlot[1]) isrSlot[1]->isrEntry();
}
#endif

// Store the bus settings and set up the pins. The EN pin keeps its current
// level, so begin() never switches the converter by itself.
// wire: I2C bus; address: 0x60..0x67 (CFG pin); enPin: UVLO/EN GPIO or -1;
// nFaultPin: nFAULT GPIO or -1. Returns false if enabled but not answering.
bool LM51261A::begin(TwoWire &wire, uint8_t address, int enPin, int nFaultPin) {
  w = &wire;
  addr = address;
  en = enPin;
  nFault = nFaultPin;
  if (nFault >= 0) pinMode(nFault, INPUT_PULLUP);
  if (en >= 0) {
    enabled = digitalRead(en) == HIGH;  // keep the current state
    pinMode(en, OUTPUT);
    digitalWrite(en, enabled ? HIGH : LOW);
  } else {
    enabled = true;
  }
  return enabled ? isConnected() : true;
}

// Detach the nFAULT interrupt.
void LM51261A::end() {
  disableFaultInterrupt();
}

// Address-only probe (no clock stretching, so a busy device NAKs).
bool LM51261A::isConnected() {
  w->beginTransmission(addr);
  return w->endTransmission() == 0;
}

// Single-register read: address, repeated start, one byte.
// reg: register; value: receives the byte.
bool LM51261A::readRegister(uint8_t reg, uint8_t &value) {
  w->beginTransmission(addr);
  w->write(reg);
  if (w->endTransmission(false) != 0) return false;
  if (w->requestFrom(addr, (uint8_t)1) != 1) return false;
  value = w->read();
  return true;
}

// Single-register write. Registers 0..3 are also kept in a shadow copy
// so enable() can restore them. reg: register; value: byte.
bool LM51261A::writeRegister(uint8_t reg, uint8_t value) {
  w->beginTransmission(addr);
  w->write(reg);
  w->write(value);
  if (w->endTransmission() != 0) return false;
  if (reg <= REG_CONFIG3) {
    shadow[reg] = value;
    dirty |= 1 << reg;
  }
  return true;
}

// Read-modify-write. reg: register; mask: bits to change; value: new
// bits (only those in mask are used).
bool LM51261A::updateBits(uint8_t reg, uint8_t mask, uint8_t value) {
  uint8_t v;
  if (!readRegister(reg, v)) return false;
  return writeRegister(reg, (v & ~mask) | (value & mask));
}

// Drive UVLO/EN. On enable, wait for the I2C interface (1-2 ms after EN
// rises) and rewrite the shadowed registers, CONFIG3 first because
// DEAD_TIME/SINGLE_DUAL lock once START is reached.
// on: EN level; readyMs: wait for I2C; restoreSettings: rewrite registers.
bool LM51261A::enable(bool on, uint32_t readyMs, bool restoreSettings) {
  if (en < 0) return false;
  digitalWrite(en, on ? HIGH : LOW);
  enabled = on;
  if (!on) {
    delayMicroseconds(5);  // EN low >= 1 us
    return true;
  }
  uint32_t t0 = millis();
  while (!isConnected()) {
    if (millis() - t0 > readyMs) return false;
    delay(1);
  }
  if (restoreSettings && dirty) {
    // CONFIG3 first: DEAD_TIME/SINGLE_DUAL are locked once START is reached.
    static const uint8_t order[] = {REG_CONFIG3, REG_CONFIG2, REG_CONFIG1,
                                    REG_VOUT};
    for (uint8_t r : order)
      if (dirty >> r & 1) {
        w->beginTransmission(addr);
        w->write(r);
        w->write(shadow[r]);
        if (w->endTransmission() != 0) return false;
      }
  }
  return true;
}

// ---- Output voltage -------------------------------------------------------
// VOUT register = volts - 6 (0x00 = 6 V .. 0x36 = 60 V). The change ramps
// at the VOUT_SLEW rate. volts: 6..60.
bool LM51261A::setVoltage(uint8_t volts) {
  if (volts < 6 || volts > 60) return false;
  return writeRegister(REG_VOUT, volts - 6);
}

// VOUT = 0x3F: output set by the ATRK/DTRK pin (reset default).
bool LM51261A::useTrackingPin() {
  return writeRegister(REG_VOUT, 0x3F);
}

// Read VOUT: 0x37..0x3F means ATRK/DTRK (returns 0), else 6 + value.
int LM51261A::voltageSetting() {
  uint8_t v;
  if (!readRegister(REG_VOUT, v)) return -1;
  v &= 0x3F;
  return v >= 0x37 ? 0 : v + 6;
}

// CONFIG1 bits 2:0 VOUT_SLEW. s: Slew value.
bool LM51261A::setSlewRate(Slew s) {
  return updateBits(REG_CONFIG1, 0x07, s);
}

// ---- Configuration --------------------------------------------------------
// CONFIG1 bits 5:4 OVP_MAX. o: 64 / 50 / 35 / 28.5 V.
bool LM51261A::setOvpMax(OvpMax o) {
  return updateBits(REG_CONFIG1, 0x30, (o & 3) << 4);
}
// CONFIG1 bit 3 NFAULT_TWARN. on: pull nFAULT on thermal warning.
bool LM51261A::setNFaultOnTempWarning(bool on) {
  return updateBits(REG_CONFIG1, 0x08, on ? 0x08 : 0);
}
// CONFIG2 bit 7 OVP_MAX_LATCH. latch: true = shut down and latch at
// OVP_MAX (EN toggle to restart), false = 1 V hysteresis.
bool LM51261A::setOvpMaxLatch(bool latch) {
  return updateBits(REG_CONFIG2, 0x80, latch ? 0x80 : 0);
}
// CONFIG2 bits 6:5 OPERATION_MODE: 0 = MODE pin, 1 = DEM, 2 (or 3) = FPWM.
// Can be changed while switching. m: MODE_PIN, MODE_DEM or MODE_FPWM.
bool LM51261A::setMode(Mode m) {
  return updateBits(REG_CONFIG2, 0x60, (m & 3) << 5);
}
// CONFIG2 bit 4 NFAULT_OVP. on: nFAULT also on OVP (else UV only).
bool LM51261A::setNFaultOnOvp(bool on) {
  return updateBits(REG_CONFIG2, 0x10, on ? 0x10 : 0);
}
// CONFIG2 bit 3 ICL_LATCH. latch: shut down when the peak limit is
// exceeded by 20 %.
bool LM51261A::setPeakLimitLatch(bool latch) {
  return updateBits(REG_CONFIG2, 0x08, latch ? 0x08 : 0);
}
// CONFIG2 bit 2 SPREAD_SPECTRUM. on: clock dithering.
bool LM51261A::setSpreadSpectrum(bool on) {
  return updateBits(REG_CONFIG2, 0x04, on ? 0x04 : 0);
}
// CONFIG2 bit 0 UVLO. on: start regardless of the UVLO pin level.
bool LM51261A::setUvloOverride(bool on) {
  return updateBits(REG_CONFIG2, 0x01, on ? 0x01 : 0);
}
// CONFIG3 bits 7:6 TSDW. t: warning margin below TSD.
bool LM51261A::setTsdWarning(TsdWarn t) {
  return updateBits(REG_CONFIG3, 0xC0, (t & 3) << 6);
}
// CONFIG3 bits 5:3 DEAD_TIME (locked after START). d: DeadTime value.
bool LM51261A::setDeadTime(DeadTime d) {
  return updateBits(REG_CONFIG3, 0x38, (d & 7) << 3);
}
// CONFIG3 bits 2:0 SINGLE_DUAL (locked after START). mode: 0..7.
bool LM51261A::setSingleDual(uint8_t mode) {
  return updateBits(REG_CONFIG3, 0x07, mode & 7);
}

// ---- State and faults -----------------------------------------------------
// OPERATION_STATE bits 3:0; STATE_UNKNOWN on I2C error.
LM51261A::State LM51261A::state() {
  uint8_t v;
  if (!readRegister(REG_OPERATION_STATE, v)) return STATE_UNKNOWN;
  return (State)(v & 0x0F);
}

// Text for a State value. s: state.
const char *LM51261A::stateName(uint8_t s) {
  static const char *n[] = {
      "Standby",  "Start",     "Active DEM", "Active FPWM",      "Bypass",
      "HB fault", "VCC fault", "Fault",      "Thermal shutdown", "VCC check"};
  return s < 10 ? n[s] : "unknown";
}

// True in ACTIVE_DEM, ACTIVE_FPWM or BYPASS.
bool LM51261A::isSwitching() {
  State s = state();
  return s == ACTIVE_DEM || s == ACTIVE_FPWM || s == BYPASS;
}

// Poll the state until it is regulating (true) or a fault state
// (false), or timeoutMs passes (false).
bool LM51261A::waitRegulating(uint32_t timeoutMs) {
  uint32_t t0 = millis();
  do {
    State s = state();
    if (s == ACTIVE_DEM || s == ACTIVE_FPWM || s == BYPASS) return true;
    if (s >= HB_FAULT && s <= THERMAL_SHUTDOWN) return false;
    delay(1);
  } while (millis() - t0 < timeoutMs);
  return false;
}

// STATUS_BYTE, or -1 on I2C error.
int LM51261A::status() {
  uint8_t v;
  return readRegister(REG_STATUS, v) ? v : -1;
}

// Reading CLEAR_FAULTS (0x06) clears every latched STATUS_BYTE flag.
bool LM51261A::clearFaults() {
  uint8_t v;
  return readRegister(REG_CLEAR_FAULTS, v);
}

// Write 1s to STATUS_BYTE to clear single flags. bits: StatusBit mask.
bool LM51261A::clearStatus(uint8_t bits) {
  w->beginTransmission(addr);
  w->write(REG_STATUS);
  w->write(bits);
  return w->endTransmission() == 0;
}

// List the set STATUS_BYTE flags, "ok" if none. s: STATUS_BYTE.
String LM51261A::statusString(uint8_t s) {
  static const char *n[] = {"TSD warning", "TSD",      "VOUT UVP", "VOUT OVP",
                            "input ILIM",  "peak ICL", "HB UVLO",  "CML (CRC)"};
  String r;
  for (int i = 7; i >= 0; i--)
    if (s >> i & 1) {
      if (r.length()) r += ", ";
      r += n[i];
    }
  return r.length() ? r : String("ok");
}

// Read registers 0x00..0x05 in one transfer (auto-increment).
// r: filled in. Does not touch 0x06, so flags stay latched.
bool LM51261A::readAll(Registers &r) {
  uint8_t b[6];
  w->beginTransmission(addr);
  w->write(REG_VOUT);
  if (w->endTransmission(false) != 0) return false;
  if (w->requestFrom(addr, (uint8_t)6) != 6) return false;  // auto-increment
  for (uint8_t &x : b) x = w->read();
  r = {b[0], b[1], b[2], b[3], b[4], b[5]};
  return true;
}

// ---- nFAULT ---------------------------------------------------------------
// nFAULT is open drain, active low (also low while shut down).
bool LM51261A::faultPinActive() const {
  return nFault >= 0 && digitalRead(nFault) == LOW;
}

// attachInterruptArg() entry point. self: the driver instance.
void IRAM_ATTR LM51261A::isrThunk(void *self) {
  static_cast<LM51261A *>(self)->isrEntry();
}

// Runs in the ISR: set the flag, count, call the user callback.
void IRAM_ATTR LM51261A::isrEntry() {
  faultFlag = true;
  faultIrqCount = faultIrqCount + 1;
  if (isrCb) isrCb(isrArg);
}

// Attach a falling-edge interrupt to nFAULT.
bool LM51261A::enableFaultInterrupt() {
  if (nFault < 0) return false;
  if (irqOn) return true;
  int irq = digitalPinToInterrupt(nFault);
  if (irq < 0) return false;
#if defined(ESP32) || defined(ESP8266)
  attachInterruptArg(irq, isrThunk, this, FALLING);
#else
  int slot = !isrSlot[0] ? 0 : !isrSlot[1] ? 1 : -1;
  if (slot < 0) return false;
  isrSlot[slot] = this;
  attachInterrupt(irq, slot ? isr1 : isr0, FALLING);
#endif
  irqOn = true;
  return true;
}

// Detach the nFAULT interrupt and free the trampoline slot.
void LM51261A::disableFaultInterrupt() {
  if (!irqOn) return;
  detachInterrupt(digitalPinToInterrupt(nFault));
#if !defined(ESP32) && !defined(ESP8266)
  for (auto &s : isrSlot)
    if (s == this) s = nullptr;
#endif
  irqOn = false;
}

// Set the ISR callback atomically. isrCallback: function or nullptr;
// arg: its argument.
void LM51261A::onFault(void (*isrCallback)(void *), void *arg) {
  noInterrupts();
  isrCb = isrCallback;
  isrArg = arg;
  interrupts();
}
