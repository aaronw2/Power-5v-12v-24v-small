// TPS55289 - Arduino driver for the TI TPS55289(-Q1). MIT licence.
#include "TPS55289.h"

#ifndef IRAM_ATTR
#define IRAM_ATTR
#endif

// Register bits
static const uint8_t IOUT_EN = 0x80;         // IOUT_LIMIT: limit on
static const uint8_t FS_EXTERNAL = 0x80;     // VOUT_FS: external divider
static const uint8_t CDC_EXTERNAL = 0x08;    // CDC: resistor on the CDC pin
static const uint8_t MODE_OE = 0x80;         // MODE: output on
static const uint8_t MODE_FSWDBL = 0x40;     // MODE: double frequency
static const uint8_t MODE_HICCUP = 0x20;     // MODE: retry after a short
static const uint8_t MODE_DISCHG = 0x10;     // MODE: discharge when off
static const uint8_t MODE_FORCE_DIS = 0x08;  // MODE: discharge now
static const uint8_t MODE_FPWM = 0x02;       // MODE: forced PWM
static const uint8_t FAULT_BITS = 0xE0;      // STATUS flags and CDC masks

#if !defined(ESP32) && !defined(ESP8266)
// Cores without attachInterruptArg(): two fixed trampolines, each slot holds
// one driver instance.
static TPS55289 *isrSlot[2];
static void isr0() {
  if (isrSlot[0]) isrSlot[0]->isrEntry();
}
static void isr1() {
  if (isrSlot[1]) isrSlot[1]->isrEntry();
}
#endif

// Store the bus settings and set up the pins. The EN pin keeps its current
// level, so begin() never switches the converter by itself.
bool TPS55289::begin(TwoWire &wire, uint8_t address, int enPin, int intPin) {
  w = &wire;
  addr = address;
  en = enPin;
  intr = intPin;
  // No internal pull-up: FB/INT may not go more than 0.3 V above the
  // chip's VCC, which is 0 V while EN is low. Pull it up to VCC outside.
  if (intr >= 0) pinMode(intr, INPUT);
  if (en >= 0) {
    enabled = digitalRead(en) == HIGH;  // keep the current state
    pinMode(en, OUTPUT);
    digitalWrite(en, enabled ? HIGH : LOW);
  } else {
    enabled = true;
  }
  return enabled ? isConnected() : true;
}

void TPS55289::end() {
  disableFaultInterrupt();
}

// Address-only probe.
bool TPS55289::isConnected() {
  w->beginTransmission(addr);
  return w->endTransmission() == 0;
}

// Single-register read: address, repeated start, one byte.
bool TPS55289::readRegister(uint8_t reg, uint8_t &value) {
  w->beginTransmission(addr);
  w->write(reg);
  if (w->endTransmission(false) != 0) return false;
  if (w->requestFrom(addr, (uint8_t)1) != 1) return false;
  value = w->read();
  return true;
}

bool TPS55289::rawWrite(uint8_t reg, uint8_t value) {
  w->beginTransmission(addr);
  w->write(reg);
  w->write(value);
  return w->endTransmission() == 0;
}

// Registers 0..6 are also kept in a shadow copy so enable() can restore them.
// OE and the forced discharge are left out: after a restart, neither may come
// back by itself.
bool TPS55289::writeRegister(uint8_t reg, uint8_t value) {
  if (!rawWrite(reg, value)) return false;
  if (reg == REG_MODE) value &= ~(MODE_OE | MODE_FORCE_DIS);
  if (reg <= REG_MODE) {
    shadow[reg] = value;
    dirty |= 1 << reg;
  }
  return true;
}

bool TPS55289::updateBits(uint8_t reg, uint8_t mask, uint8_t value) {
  uint8_t v;
  if (!readRegister(reg, v)) return false;
  return writeRegister(reg, (v & ~mask) | (value & mask));
}

// Drive EN/UVLO. On enable, wait for the I2C interface and rewrite the
// shadowed registers. The output is off here, so their order only matters for
// REF: low byte first, then the high byte.
bool TPS55289::enable(bool on, uint32_t readyMs, bool restoreSettings) {
  if (en < 0) return false;
  digitalWrite(en, on ? HIGH : LOW);
  enabled = on;
  if (!on) return true;
  uint32_t t0 = millis();
  while (!isConnected()) {
    if (millis() - t0 > readyMs) return false;
    delay(1);
  }
  if (!restoreSettings || outputOn()) return true;  // on: nothing was lost
  for (uint8_t r = 0; r <= REG_MODE; r++)
    if ((dirty >> r & 1) && !rawWrite(r, shadow[r])) return false;
  return true;
}

// ---- MODE register --------------------------------------------------------
bool TPS55289::modeBit(uint8_t bit, bool on) {
  return updateBits(REG_MODE, bit, on ? bit : 0);
}
bool TPS55289::output(bool on) {
  return modeBit(MODE_OE, on);
}
bool TPS55289::outputOn() {
  uint8_t v;
  return readRegister(REG_MODE, v) && (v & MODE_OE);
}
bool TPS55289::outputIsOff() {
  uint8_t v;
  return readRegister(REG_MODE, v) && !(v & MODE_OE);
}
bool TPS55289::setForcedPwm(bool on) {
  return modeBit(MODE_FPWM, on);
}
bool TPS55289::setFrequencyDoubling(bool on) {
  return modeBit(MODE_FSWDBL, on);
}
bool TPS55289::setHiccup(bool on) {
  return modeBit(MODE_HICCUP, on);
}
bool TPS55289::setDischarge(bool on) {
  return modeBit(MODE_DISCHG, on);
}
bool TPS55289::setForceDischarge(bool on) {
  return modeBit(MODE_FORCE_DIS, on);
}

// ---- Output voltage -------------------------------------------------------
// VREF = 45 mV + REF * 0.5645 mV and VOUT = VREF / ratio (Equation 8). That is
//   VOUT = 0.2 V * (range + 1) + REF * 2.5 mV * (range + 1)
// for the four ratios 0.2256, 0.1128, 0.0752 and 0.0564. It agrees with Table
// 7-6: 0.8 V at REF = 0xF0, 0x50, 0x1A and 0x00, full scale at 0x780.
bool TPS55289::setRange(Range r) {
  return outputIsOff() && updateBits(REG_VOUT_FS, 0x03, r & 3);
}

bool TPS55289::setExternalFeedback(bool external) {
  return outputIsOff() &&
         updateBits(REG_VOUT_FS, FS_EXTERNAL, external ? FS_EXTERNAL : 0);
}

bool TPS55289::setVoltage(uint32_t mv) {
  uint8_t fs;
  if (!readRegister(REG_VOUT_FS, fs) || (fs & FS_EXTERNAL)) return false;
  uint8_t k = (fs & 3) + 1;
  if (mv < MIN_MV || mv > maxMv((Range)(fs & 3))) return false;
  // In units of 0.5 mV one step is 5 * k. Round to the nearest step.
  uint16_t ref = (2 * (mv - 200UL * k) + 5 * k / 2) / (5 * k);
  return writeRegister(REG_REF_LSB, ref & 0xFF) &&
         writeRegister(REG_REF_MSB, ref >> 8);
}

int32_t TPS55289::voltageSetting() {
  uint8_t fs, lo, hi;
  if (!readRegister(REG_VOUT_FS, fs) || !readRegister(REG_REF_LSB, lo) ||
      !readRegister(REG_REF_MSB, hi))
    return -1;
  if (fs & FS_EXTERNAL) return 0;
  uint8_t k = (fs & 3) + 1;
  int32_t ref = (hi & 7) << 8 | lo;
  return 200L * k + ref * 5 * k / 2;
}

// VOUT_SR bits 1:0.
bool TPS55289::setSlewRate(Slew s) {
  return updateBits(REG_VOUT_SR, 0x03, s & 3);
}

// ---- Output current -------------------------------------------------------
// IOUT_LIMIT bits 6:0: 0.5 mV per step between ISP and ISN. mA x mOhm = uV.
bool TPS55289::setCurrentLimit(uint32_t ma, float senseMohm) {
  float steps = ma * senseMohm / 500.0f + 0.001f;  // 0.001: float rounding
  if (!(steps >= 1.0f && steps < 128.0f)) return false;
  return writeRegister(REG_IOUT_LIMIT, IOUT_EN | (uint8_t)steps);
}

bool TPS55289::disableCurrentLimit() {
  return updateBits(REG_IOUT_LIMIT, IOUT_EN, 0);
}

int32_t TPS55289::currentLimitMa(float senseMohm) {
  uint8_t v;
  if (!readRegister(REG_IOUT_LIMIT, v)) return -1;
  if (!(v & IOUT_EN) || senseMohm <= 0) return 0;
  return (int32_t)((v & 0x7F) * 500.0f / senseMohm + 0.5f);
}

// VOUT_SR bits 5:4.
bool TPS55289::setOcpDelay(OcpDelay d) {
  return updateBits(REG_VOUT_SR, 0x30, (d & 3) << 4);
}

// CDC bits 3:0: internal compensation, 0.1 V per step.
bool TPS55289::setCableCompensation(uint8_t tenths) {
  if (tenths > 7) return false;
  return updateBits(REG_CDC, CDC_EXTERNAL | 0x07, tenths);
}

// ---- Status ---------------------------------------------------------------
// The mask bits in CDC sit at the same places as the STATUS flags.
bool TPS55289::setFaultMask(uint8_t bits) {
  return updateBits(REG_CDC, FAULT_BITS, bits);
}

int TPS55289::status() {
  uint8_t v;
  return readRegister(REG_STATUS, v) ? v : -1;
}

String TPS55289::statusString(uint8_t s) {
  String r;
  if (s & ST_SCP) r += "short circuit, ";
  if (s & ST_OCP) r += "current limit, ";
  if (s & ST_OVP) r += "overvoltage, ";
  return r.length() ? r.substring(0, r.length() - 2) : String("ok");
}

const char *TPS55289::operationName(uint8_t s) {
  static const char *const n[] = {"boost", "buck", "buck-boost", "-"};
  return n[s & 3];
}

bool TPS55289::readAll(Registers &r) {
  uint8_t b[7];
  for (uint8_t i = 0; i < 7; i++)
    if (!readRegister(i, b[i])) return false;
  r.ref = (uint16_t)(b[1] << 8 | b[0]);
  r.ioutLimit = b[2];
  r.voutSr = b[3];
  r.voutFs = b[4];
  r.cdc = b[5];
  r.mode = b[6];
  return true;
}

// ---- FB/INT ---------------------------------------------------------------
bool TPS55289::faultPinActive() const {
  return intr >= 0 && digitalRead(intr) == LOW;
}

void IRAM_ATTR TPS55289::isrThunk(void *self) {
  static_cast<TPS55289 *>(self)->isrEntry();
}

// Runs in the ISR: set the flag, count, call the user callback.
void IRAM_ATTR TPS55289::isrEntry() {
  faultFlag = true;
  faultIrqCount = faultIrqCount + 1;
  if (isrCb) isrCb(isrArg);
}

bool TPS55289::enableFaultInterrupt() {
  if (intr < 0) return false;
  if (irqOn) return true;
  int irq = digitalPinToInterrupt(intr);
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

void TPS55289::disableFaultInterrupt() {
  if (!irqOn) return;
  detachInterrupt(digitalPinToInterrupt(intr));
#if !defined(ESP32) && !defined(ESP8266)
  for (auto &s : isrSlot)
    if (s == this) s = nullptr;
#endif
  irqOn = false;
}

void TPS55289::onFault(void (*isrCallback)(void *), void *arg) {
  noInterrupts();
  isrCb = isrCallback;
  isrArg = arg;
  interrupts();
}
