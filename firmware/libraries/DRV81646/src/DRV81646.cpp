// DRV81646 - Arduino driver for the TI DRV81646. MIT licence.
#include "DRV81646.h"

#ifndef IRAM_ATTR
#define IRAM_ATTR
#endif

// Timing (datasheet 5.6): tH_SCLK >= 1 us (nSCS low to first SCLK),
// tNSCS_H >= 1 us, tD_LATCH <= 2 us.
static constexpr uint8_t T_HOLD_US = 2;
static constexpr uint8_t T_LATCH_US = 3;

#if !defined(ESP32) && !defined(ESP8266)
// Cores without attachInterruptArg(): two fixed trampolines, each slot holds
// one driver instance.
static DRV81646 *isrSlot[2];
static void isr0() {
  if (isrSlot[0]) isrSlot[0]->isrEntry();
}
static void isr1() {
  if (isrSlot[1]) isrSlot[1]->isrEntry();
}
#endif

// Build one SDI byte: CH4..CH1 in bits 7:4, R/W in bit 3, parity in 2:0
// (P2 = B7^B6^B5, P1 = B6^B5^B4, P0 = B5^B4^B3).
// nibble: outputs, bit 0 = OUT1; write: R/W = 1 (else read only);
// badParity: flip P0 to make a deliberately bad frame.
uint8_t DRV81646::frame(uint8_t nibble, bool write, bool badParity) {
  uint8_t b = (nibble & 0xF) << 4 | (write ? 0x08 : 0);
  auto bt = [&](int n) { return (b >> n) & 1; };
  uint8_t p = (bt(7) ^ bt(6) ^ bt(5)) << 2 | (bt(6) ^ bt(5) ^ bt(4)) << 1 |
              (bt(5) ^ bt(4) ^ bt(3));
  if (badParity) p ^= 1;
  return b | p;
}

// Collect the CHx state bits (response bits 0, 2, 4, 6) into bits 0..3.
// r: response byte.
uint8_t DRV81646::decodeState(uint8_t r) {
  return (r & 1) | (r >> 1 & 2) | (r >> 2 & 4) | (r >> 3 & 8);
}

// Collect the FAULTx bits (response bits 1, 3, 5, 7) into bits 0..3.
// r: response byte.
uint8_t DRV81646::decodeFault(uint8_t r) {
  return decodeState(r >> 1);
}

// Hardware SPI setup: mode 1, MSB first, clock limited to 2 MHz
// (tSCLK >= 500 ns). csPin: nSCS; devices: chain length 1..8; bus: SPI
// object (already begun); hz: clock; misoPin: read for SPISTAT (-1 = skip);
// nFaultPin: nFAULT GPIO or -1.
bool DRV81646::begin(uint8_t csPin, uint8_t devices, SPIClass &bus, uint32_t hz,
                     int misoPin, int nFaultPin) {
  if (!devices || devices > MAX_DEVICES) return false;
  soft = false;
  spi = &bus;
  // tSCLK >= 500 ns -> 2 MHz max
  settings = SPISettings(hz > 2000000 ? 2000000 : hz, MSBFIRST, SPI_MODE1);
  cs = csPin;
  miso = misoPin;
  nDev = devices;
  nFault = nFaultPin;
  pinMode(cs, OUTPUT);
  digitalWrite(cs, HIGH);
  if (nFault >= 0) pinMode(nFault, INPUT_PULLUP);
  return true;
}

// Bit-banged setup on any pins. MOSI idles high so SPISTAT is valid.
// csPin, sckPin, mosiPin, misoPin: SPI pins (MISO needs a pull-up, SDO is
// open drain); devices: chain length; nFaultPin: nFAULT or -1;
// halfPeriodUs: half SCLK period (>= 1 us).
bool DRV81646::beginSoftware(uint8_t csPin, uint8_t sckPin, uint8_t mosiPin,
                             uint8_t misoPin, uint8_t devices, int nFaultPin,
                             uint8_t halfPeriodUs) {
  if (!devices || devices > MAX_DEVICES) return false;
  soft = true;
  cs = csPin;
  sck = sckPin;
  mosi = mosiPin;
  miso = misoPin;
  nDev = devices;
  nFault = nFaultPin;
  half = halfPeriodUs ? halfPeriodUs : 1;
  pinMode(cs, OUTPUT);
  digitalWrite(cs, HIGH);
  pinMode(sck, OUTPUT);
  digitalWrite(sck, LOW);
  pinMode(mosi, OUTPUT);
  digitalWrite(mosi, HIGH);  // SDI high for SPISTAT
  pinMode(miso, INPUT);      // open drain, external pull-up
  if (nFault >= 0) pinMode(nFault, INPUT_PULLUP);
  return true;
}

// Detach the nFAULT interrupt.
void DRV81646::end() {
  disableFaultInterrupt();
}

// Clock one byte, MSB first, SPI mode 1: raise SCLK (device shifts SDO),
// set SDI, wait, sample SDO, lower SCLK (device samples SDI).
// out: byte to send. Returns the byte received.
uint8_t DRV81646::softByte(uint8_t out) {
  uint8_t in = 0;
  for (int i = 7; i >= 0; i--) {
    // Mode 1: device shifts SDO on the rising edge, samples SDI on falling.
    digitalWrite(sck, HIGH);
    digitalWrite(mosi, out >> i & 1);
    delayMicroseconds(half);
    in = in << 1 | (digitalRead(miso) ? 1 : 0);
    digitalWrite(sck, LOW);
    delayMicroseconds(half);
  }
  return in;
}

// One nSCS frame for the whole chain. Bytes are sent last device first
// and the received bytes are put back in device order. SPISTAT is sampled
// between nSCS falling and the first SCLK (tH_SCLK >= 1 us) with SDI high.
// After nSCS rises, waits tD_LATCH for the outputs to update.
// tx, rx: one byte per device (device 0 = first in the chain);
// spiStat: receives SPISTAT.
bool DRV81646::transfer(const uint8_t *tx, uint8_t *rx, bool &spiStat) {
  if (cs < 0) return false;
  uint8_t out[MAX_DEVICES], in[MAX_DEVICES];
  for (uint8_t i = 0; i < nDev; i++) out[i] = tx[nDev - 1 - i];  // last first

  if (soft) {
    digitalWrite(mosi, HIGH);
    digitalWrite(cs, LOW);
    delayMicroseconds(T_HOLD_US);
    spiStat = digitalRead(miso);
    for (uint8_t i = 0; i < nDev; i++) in[i] = softByte(out[i]);
    digitalWrite(mosi, HIGH);
    delayMicroseconds(half);
    digitalWrite(cs, HIGH);
  } else {
    spi->beginTransaction(settings);
    // Leave MOSI high for the SPISTAT window: clock out 0xFF while nSCS is
    // still high (the devices ignore SCLK then).
    spi->transfer(0xFF);
    digitalWrite(cs, LOW);
    delayMicroseconds(T_HOLD_US);
    spiStat = miso >= 0 ? digitalRead(miso) : true;
    for (uint8_t i = 0; i < nDev; i++) in[i] = spi->transfer(out[i]);
    delayMicroseconds(1);
    digitalWrite(cs, HIGH);
    spi->endTransaction();
  }
  delayMicroseconds(T_LATCH_US);
  for (uint8_t i = 0; i < nDev; i++) rx[nDev - 1 - i] = in[i];
  return true;
}

// Build a Status from the per-device response bytes.
// st: filled in; rx: responses; spiStat: sampled SPISTAT.
void DRV81646::fill(Status &st, const uint8_t *rx, bool spiStat) const {
  st = Status();
  st.ok = true;
  st.spiStat = spiStat;
  st.noResponse = true;
  for (uint8_t d = 0; d < nDev; d++) {
    st.raw[d] = rx[d];
    st.noResponse &= rx[d] == 0xFF;
    st.state |= (uint32_t)decodeState(rx[d]) << (4 * d);
    st.fault |= (uint32_t)decodeFault(rx[d]) << (4 * d);
  }
}

// Read-only frame (R/W = 0): outputs stay as they are. st: filled in.
bool DRV81646::read(Status &st) {
  uint8_t tx[MAX_DEVICES], rx[MAX_DEVICES];
  for (uint8_t d = 0; d < nDev; d++) tx[d] = frame(cmd >> (4 * d), false);
  bool ss;
  if (!transfer(tx, rx, ss)) return st.ok = false;
  fill(st, rx, ss);
  return true;
}

// Write frame for all devices. The new state is remembered only after a
// successful transfer; with st, a read follows to report SPISTAT for the
// write and the resulting states.
// outputs: bit c = channel c on; st: optional status after the write.
bool DRV81646::write(uint32_t outputs, Status *st) {
  uint32_t mask = nDev >= 8 ? 0xFFFFFFFFu : (1ul << (4 * nDev)) - 1;
  outputs &= mask;
  uint8_t tx[MAX_DEVICES], rx[MAX_DEVICES];
  for (uint8_t d = 0; d < nDev; d++) tx[d] = frame(outputs >> (4 * d), true);
  bool ss;
  if (!transfer(tx, rx, ss)) return false;
  cmd = outputs;
  if (st) return read(*st);
  return true;
}

// Change one channel and write all. channel: 0..channels()-1; on: state;
// st: optional status after the write.
bool DRV81646::set(uint8_t channel, bool on, Status *st) {
  if (channel >= channels()) return false;
  uint32_t o = on ? cmd | 1ul << channel : cmd & ~(1ul << channel);
  return write(o, st);
}

// Change the four channels of one device. device: chain index;
// nibble: bit 0 = OUT1; st: optional status after the write.
bool DRV81646::setDevice(uint8_t device, uint8_t nibble, Status *st) {
  if (device >= nDev) return false;
  uint32_t o = (cmd & ~(0xFul << (4 * device))) | (uint32_t)(nibble & 0xF)
                                                      << (4 * device);
  return write(o, st);
}

// Channel on for ms, then off. Blocks for ms.
bool DRV81646::pulse(uint8_t channel, uint32_t ms) {
  if (!set(channel, true)) return false;
  delay(ms);
  return set(channel, false);
}

// Turn on only this channel, wait ms, read (faults since the write),
// check nFAULT, turn everything off and read again.
// channel: 0-based; ms: on time; onStatus: receives the status while on.
bool DRV81646::checkChannel(uint8_t channel, uint32_t ms, Status *onStatus) {
  if (channel >= channels()) return false;
  Status on, off;
  if (!write(1ul << channel, &on)) return false;
  delay(ms);
  read(on);  // fault bits since the write
  bool pin = faultPinActive();
  write(0, &off);
  if (onStatus) *onStatus = on;
  return on.spiStat && !on.noResponse && on.state == (1ul << channel) &&
         !on.fault && !pin && off.state == 0;
}

// Send the current outputs with bad parity (ignored by the device), then
// two reads: the first must report SPISTAT = 0, the second 1.
bool DRV81646::testParityDetection() {
  uint8_t tx[MAX_DEVICES], rx[MAX_DEVICES];
  for (uint8_t d = 0; d < nDev; d++) tx[d] = frame(cmd >> (4 * d), true, true);
  bool ss;
  if (!transfer(tx, rx, ss)) return false;
  Status a, b;
  read(a);  // reports the bad frame
  read(b);  // reports the good read
  return !a.spiStat && b.spiStat;
}

// ---- nFAULT ---------------------------------------------------------------
// nFAULT is open drain, active low.
bool DRV81646::faultPinActive() const {
  return nFault >= 0 && digitalRead(nFault) == LOW;
}

// attachInterruptArg() entry point. self: the driver instance.
void IRAM_ATTR DRV81646::isrThunk(void *self) {
  static_cast<DRV81646 *>(self)->isrEntry();
}

// Runs in the ISR: set the flag, count, call the user callback.
void IRAM_ATTR DRV81646::isrEntry() {
  faultFlag = true;
  faultIrqCount = faultIrqCount + 1;
  if (isrCb) isrCb(isrArg);
}

// Attach a falling-edge interrupt to nFAULT; if it is already low the
// pending flag is set at once.
bool DRV81646::enableFaultInterrupt() {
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
  if (faultPinActive()) faultFlag = true;
  return true;
}

// Detach the nFAULT interrupt and free the trampoline slot.
void DRV81646::disableFaultInterrupt() {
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
void DRV81646::onFault(void (*isrCallback)(void *), void *arg) {
  noInterrupts();
  isrCb = isrCallback;
  isrArg = arg;
  interrupts();
}
