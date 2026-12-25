// CYPD3177 - Arduino driver for the Infineon (Cypress) EZ-PD BCR USB-PD sink
// controller. MIT licence.
#include "CYPD3177.h"

namespace cypd {

// Serialises the chip between tasks on ESP32 (recursive: command() polls).
struct Lock {
#if defined(ESP32)
  SemaphoreHandle_t m;
  explicit Lock(const CYPD3177 *d) : m(d->mtx) {
    if (m) xSemaphoreTakeRecursive(m, portMAX_DELAY);
  }
  ~Lock() {
    if (m) xSemaphoreGiveRecursive(m);
  }
#else
  explicit Lock(const CYPD3177 *) {}
#endif
};

#if !defined(ESP32) && !defined(ESP8266)
// Cores without attachInterruptArg(): two fixed trampolines, each slot holds
// one driver instance.
static CYPD3177 *isrSlot[2];
static void isr0() {
  if (isrSlot[0]) isrSlot[0]->isrEntry();
}
static void isr1() {
  if (isrSlot[1]) isrSlot[1]->isrEntry();
}
#endif

static const uint8_t SNKP_SIGNATURE[4] = {
    0x50, 0x4B, 0x4E, 0x53};             // "SNKP" as a little-endian word
static constexpr size_t I2C_CHUNK = 32;  // fits every Wire buffer

// Read a little-endian 32-bit value.
// b: 4 bytes, least significant first.
static uint32_t le32(const uint8_t *b) {
  return b[0] | (b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}
// Store a 32-bit value little-endian.
// b: 4-byte destination; v: value.
static void put32(uint8_t *b, uint32_t v) {
  b[0] = v;
  b[1] = v >> 8;
  b[2] = v >> 16;
  b[3] = v >> 24;
}

// ============================================================================
// PDO / RDO helpers
// ============================================================================
// Decode a PDO. Bits 31:30 give the type; augmented PDOs (11b) use bits
// 29:28 for the sub-type (PPS, EPR AVS, SPR AVS). Units per USB PD 6.4.1:
// fixed/variable 50 mV / 10 mA, battery 250 mW, PPS 100 mV / 50 mA.
// raw: the 32-bit PDO.
Pdo Pdo::decode(uint32_t raw) {
  Pdo p;
  p.raw = raw;
  switch (raw >> 30) {
    case 0:  // fixed supply
      p.type = PDO_FIXED;
      p.maxMa = (raw & 0x3FF) * 10;
      p.minMv = p.maxMv = ((raw >> 10) & 0x3FF) * 50;
      p.eprCapable = raw >> 23 & 1;
      p.unchunkedExt = raw >> 24 & 1;
      p.dualRoleData = raw >> 25 & 1;
      p.usbComm = raw >> 26 & 1;
      p.unconstrained = raw >> 27 & 1;
      p.usbSuspend = raw >> 28 & 1;
      p.dualRolePower = raw >> 29 & 1;
      break;
    case 1:  // variable supply
      p.type = PDO_VARIABLE;
      p.maxMa = (raw & 0x3FF) * 10;
      p.minMv = ((raw >> 10) & 0x3FF) * 50;
      p.maxMv = ((raw >> 20) & 0x3FF) * 50;
      break;
    case 2:  // battery
      p.type = PDO_BATTERY;
      p.maxMw = (raw & 0x3FF) * 250;
      p.minMv = ((raw >> 10) & 0x3FF) * 50;
      p.maxMv = ((raw >> 20) & 0x3FF) * 50;
      break;
    default:  // augmented PDO
      switch ((raw >> 28) & 3) {
        case 0:  // SPR PPS
          p.type = PDO_PPS;
          p.maxMa = (raw & 0x7F) * 50;
          p.minMv = ((raw >> 8) & 0xFF) * 100;
          p.maxMv = ((raw >> 17) & 0xFF) * 100;
          p.ppsPowerLimited = raw >> 27 & 1;
          break;
        case 1:  // EPR AVS
          p.type = PDO_EPR_AVS;
          p.maxMw = (raw & 0xFF) * 1000;
          p.minMv = ((raw >> 8) & 0xFF) * 100;
          p.maxMv = ((raw >> 17) & 0x1FF) * 100;
          break;
        case 2: {  // SPR AVS (PD 3.2): max current at 15 V and at 20 V
          p.type = PDO_SPR_AVS;
          uint32_t i15 = (raw & 0x3FF) * 10, i20 = ((raw >> 10) & 0x3FF) * 10;
          p.minMv = 9000;
          p.maxMv = i20 ? 20000 : 15000;
          p.maxMa = i15 > i20 ? i15 : i20;
          break;
        }
        default: p.type = PDO_UNKNOWN;
      }
  }
  if (!p.maxMw) p.maxMw = p.maxMv * p.maxMa / 1000;
  return p;
}

// Format a milli-unit value as units with dp decimals (also used for A and
// W). mv: value in milli-units; dp: decimal places.
static String volts(uint32_t mv, int dp) {
  return String(mv / 1000.0f, dp);
}

// One-line description of the PDO for printing.
String Pdo::toString() const {
  // String(float) rather than printf("%f"): works on AVR too
  switch (type) {
    case PDO_FIXED:
      return "Fixed " + volts(maxMv, 2) + " V " + volts(maxMa, 2) + " A (" +
             volts(maxMw, 1) + " W)";
    case PDO_VARIABLE:
      return "Variable " + volts(minMv, 2) + "-" + volts(maxMv, 2) + " V " +
             volts(maxMa, 2) + " A";
    case PDO_BATTERY:
      return "Battery " + volts(minMv, 2) + "-" + volts(maxMv, 2) + " V " +
             volts(maxMw, 2) + " W";
    case PDO_PPS:
      return "PPS " + volts(minMv, 1) + "-" + volts(maxMv, 1) + " V " +
             volts(maxMa, 2) + " A" +
             (ppsPowerLimited ? " (power limited)" : "");
    case PDO_EPR_AVS:
      return "EPR AVS " + volts(minMv, 1) + "-" + volts(maxMv, 1) + " V " +
             volts(maxMw, 0) + " W";
    case PDO_SPR_AVS:
      return "SPR AVS " + volts(minMv, 1) + "-" + volts(maxMv, 1) + " V " +
             volts(maxMa, 2) + " A";
    default: return "Unknown PDO 0x" + String(raw, HEX);
  }
}

// Sink fixed PDO: bits 19:10 voltage / 50 mV, 9:0 current / 10 mA, 26 USB
// comms, 27 unconstrained, 28 higher capability.
// mv, ma: voltage and operating current; flags as in the header.
uint32_t makeFixedPdo(uint32_t mv, uint32_t ma, bool higherCapability,
                      bool unconstrained, bool usbComm) {
  return ((mv / 50) & 0x3FF) << 10 | ((ma / 10) & 0x3FF) |
         (uint32_t)usbComm << 26 | (uint32_t)unconstrained << 27 |
         (uint32_t)higherCapability << 28;
}
// Sink variable PDO (type 01b): 29:20 max V, 19:10 min V (50 mV), 9:0
// current (10 mA). minMv, maxMv: range; ma: operating current.
uint32_t makeVariablePdo(uint32_t minMv, uint32_t maxMv, uint32_t ma) {
  return 1ul << 30 | ((maxMv / 50) & 0x3FF) << 20 |
         ((minMv / 50) & 0x3FF) << 10 | ((ma / 10) & 0x3FF);
}
// Sink battery PDO (type 10b): 29:20 max V, 19:10 min V (50 mV), 9:0
// power (250 mW). minMv, maxMv: range; mw: operating power.
uint32_t makeBatteryPdo(uint32_t minMv, uint32_t maxMv, uint32_t mw) {
  return 2ul << 30 | ((maxMv / 50) & 0x3FF) << 20 |
         ((minMv / 50) & 0x3FF) << 10 | ((mw / 250) & 0x3FF);
}
// Sink PPS APDO (type 11b, sub-type 00b): 24:17 max V, 15:8 min V
// (100 mV), 6:0 current (50 mA). minMv, maxMv: range; ma: max current.
uint32_t makePpsPdo(uint32_t minMv, uint32_t maxMv, uint32_t ma) {
  return 3ul << 30 | ((maxMv / 100) & 0xFF) << 17 |
         ((minMv / 100) & 0xFF) << 8 | ((ma / 50) & 0x7F);
}

// Fixed/variable RDO: 31:28 object position, 26 mismatch, 25 USB comms,
// 24 no USB suspend, 19:10 operating current, 9:0 max current (10 mA).
// position: 1-based source PDO index; opMa, maxMa: currents.
uint32_t makeFixedRdo(uint8_t position, uint32_t opMa, uint32_t maxMa,
                      bool mismatch, bool usbComm, bool noUsbSuspend) {
  return (uint32_t)(position & 0xF) << 28 | (uint32_t)mismatch << 26 |
         (uint32_t)usbComm << 25 | (uint32_t)noUsbSuspend << 24 |
         ((opMa / 10) & 0x3FF) << 10 | ((maxMa / 10) & 0x3FF);
}
// PPS RDO: 31:28 position, 26 mismatch, 25 USB comms, 24 no suspend,
// 20:9 voltage (20 mV), 6:0 current (50 mA).
// position: 1-based APDO index; mv: output voltage; ma: current.
uint32_t makePpsRdo(uint8_t position, uint32_t mv, uint32_t ma, bool mismatch,
                    bool usbComm, bool noUsbSuspend) {
  return (uint32_t)(position & 0xF) << 28 | (uint32_t)mismatch << 26 |
         (uint32_t)usbComm << 25 | (uint32_t)noUsbSuspend << 24 |
         ((mv / 20) & 0xFFF) << 9 | ((ma / 50) & 0x7F);
}

// Decode an RDO. The current/power fields depend on the PDO type the RDO
// points at. raw: the RDO; forType: type of that PDO.
Rdo Rdo::decode(uint32_t raw, PdoType forType) {
  Rdo r;
  r.raw = raw;
  r.position = raw >> 28 & 0xF;
  r.giveBack = raw >> 27 & 1;
  r.mismatch = raw >> 26 & 1;
  r.usbComm = raw >> 25 & 1;
  r.noUsbSuspend = raw >> 24 & 1;
  switch (forType) {
    case PDO_PPS:
      r.ppsMv = ((raw >> 9) & 0xFFF) * 20;
      r.opMa = r.maxMa = (raw & 0x7F) * 50;
      break;
    case PDO_BATTERY:  // values are mW
      r.opMa = ((raw >> 10) & 0x3FF) * 250;
      r.maxMa = (raw & 0x3FF) * 250;
      break;
    default: r.opMa = ((raw >> 10) & 0x3FF) * 10; r.maxMa = (raw & 0x3FF) * 10;
  }
  return r;
}

// Map a response/event code to text. c: Response value.
const char *responseName(uint8_t c) {
  switch (c) {
    case RESP_NONE: return "no response";
    case RESP_SUCCESS: return "success";
    case RESP_INVALID_COMMAND: return "invalid command";
    case RESP_COMMAND_FAILED: return "command failed";
    case RESP_INVALID_ARGUMENT: return "invalid command/argument";
    case RESP_NOT_SUPPORTED: return "not supported";
    case RESP_TRANSACTION_FAILED: return "transaction failed (no GoodCRC)";
    case RESP_PD_COMMAND_FAILED:
      return "PD command failed (not attached / not ready)";
    case RESP_PORT_BUSY: return "port busy";
    case EVT_RESET_COMPLETE: return "reset complete";
    case EVT_QUEUE_OVERFLOW: return "message queue overflow";
    case EVT_OVERCURRENT: return "VBUS overcurrent";
    case EVT_OVERVOLTAGE: return "VBUS overvoltage";
    case EVT_CONNECTED: return "Type-C attach";
    case EVT_DISCONNECTED: return "Type-C detach";
    case EVT_CONTRACT_DONE: return "PD contract negotiation complete";
    case EVT_SWAP_DONE: return "swap complete";
    case EVT_PS_RDY: return "PS_RDY received";
    case EVT_GOTO_MIN: return "GotoMin received";
    case EVT_ACCEPT: return "Accept received";
    case EVT_REJECT: return "Reject received";
    case EVT_WAIT: return "Wait received";
    case EVT_HARD_RESET_RX: return "Hard reset received";
    case EVT_VDM_RX: return "VDM received";
    case EVT_SOURCE_CAPS: return "Source capabilities received";
    case EVT_SINK_CAPS: return "Sink capabilities received";
    case EVT_HARD_RESET_TX: return "Hard reset sent";
    case EVT_SOFT_RESET_TX: return "Soft reset sent";
    case EVT_SOURCE_DISABLED: return "source disabled (no PD)";
    case EVT_NO_VDM_RESPONSE: return "no VDM response";
    case EVT_ERROR_RECOVERY: return "Type-C error recovery";
    case EVT_BATTERY_STATUS: return "Battery_Status received";
    case EVT_ALERT: return "Alert received";
    case EVT_NOT_SUPPORTED_RX: return "Not_Supported received";
    case EVT_RP_CHANGE: return "Rp change";
    case EVT_EXT_MESSAGE: return "extended message received";
    case EVT_CC_OVP: return "CC overvoltage";
    case RESP_I2C_ERROR: return "I2C error";
    case RESP_TIMEOUT: return "timeout";
    default: return "unknown";
  }
}

// ============================================================================
// Low level
// ============================================================================
// Store the bus settings, create the mutex (ESP32), set up HPI_INT, drain
// the queue and set the default event mask.
// wire: I2C bus; address: 7-bit address; intPinNum: HPI_INT GPIO or -1;
// useInterrupt: attach a falling-edge interrupt to the pin.
bool CYPD3177::begin(TwoWire &wire, uint8_t address, int intPinNum,
                     bool useInterrupt) {
  w = &wire;
  addr = address;
  intPin = intPinNum;
#if defined(ESP32)
  if (!mtx) mtx = xSemaphoreCreateRecursiveMutex();
#endif
  if (intPin >= 0) pinMode(intPin, INPUT_PULLUP);
  if (intPin >= 0 && useInterrupt) enableInterrupt();
  if (!isConnected()) return false;
  poll();  // drop anything queued since power-up (reset complete etc.)
  setEventMask(EM_CONNECT | EM_DISCONNECT | EM_CONTRACT | EM_SOURCE_CAPS |
               EM_OVERVOLTAGE | EM_OVERCURRENT | EM_ERRORS | EM_CTRL_MSG);
  return true;
}

// Stop the event task (ESP32) and detach the interrupt.
void CYPD3177::end() {
#if defined(ESP32)
  stopEventTask();
#endif
  disableInterrupt();
}

// ---- Interrupt --------------------------------------------------------------
// attachInterruptArg() entry point. self: the driver instance.
void IRAM_ATTR CYPD3177::isrThunk(void *self) {
  static_cast<CYPD3177 *>(self)->isrEntry();
}

// Runs in the ISR: set the pending flag, count, call the user callback
// and wake the notify task. No I2C here.
void IRAM_ATTR CYPD3177::isrEntry() {
  irqFlag = true;
  irqCount = irqCount + 1;
  if (isrCb) isrCb(isrArg);
#if defined(ESP32)
  if (notifyTask) {
    BaseType_t woken = pdFALSE;
    vTaskNotifyGiveFromISR(notifyTask, &woken);
    if (woken) portYIELD_FROM_ISR();
  }
#endif
}

// Attach the falling-edge interrupt on intPin. If the pin is already low
// (events queued before attach) the pending flag is set so poll() runs.
bool CYPD3177::enableInterrupt() {
  if (intPin < 0) return false;
  if (irqOn) return true;
  int irq = digitalPinToInterrupt(intPin);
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
  // Already low (events queued before the edge could be seen): treat as fired
  irqFlag = digitalRead(intPin) == LOW;
  return true;
}

// Detach the interrupt and free the trampoline slot.
void CYPD3177::disableInterrupt() {
  if (!irqOn) return;
  detachInterrupt(digitalPinToInterrupt(intPin));
#if !defined(ESP32) && !defined(ESP8266)
  for (auto &s : isrSlot)
    if (s == this) s = nullptr;
#endif
  irqOn = false;
}

// True if the ISR fired or HPI_INT is still low.
bool CYPD3177::interruptPending() const {
  return irqFlag || (intPin >= 0 && digitalRead(intPin) == LOW);
}

// Set the ISR callback with interrupts off so the ISR never sees a
// half-updated pair. isrCallback: function or nullptr; arg: its argument.
void CYPD3177::onInterrupt(void (*isrCallback)(void *), void *arg) {
  noInterrupts();
  isrCb = isrCallback;
  isrArg = arg;
  interrupts();
}

#if defined(ESP32)
// Event task body: wait for a notification from the ISR (1 s safety
// timeout) or the poll period without an interrupt, then poll().
// self: the driver instance.
void CYPD3177::eventTaskFn(void *self) {
  CYPD3177 *d = static_cast<CYPD3177 *>(self);
  for (;;) {
    // With the interrupt, block until it fires (1 s safety net); else poll.
    uint32_t wait = d->irqOn ? 1000 : d->eventPollMs;
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait));
    d->poll();
  }
}

// Create the event task and make the ISR wake it.
// pollMs: period without interrupt; priority, stackBytes, core: FreeRTOS
// task settings.
bool CYPD3177::startEventTask(uint32_t pollMs, UBaseType_t priority,
                              uint32_t stackBytes, int core) {
  if (eventTask) return true;
  eventPollMs = pollMs ? pollMs : 1;
  if (xTaskCreatePinnedToCore(eventTaskFn, "cypd3177", stackBytes, this,
                              priority, &eventTask, core) != pdPASS) {
    eventTask = nullptr;
    return false;
  }
  notifyTask = eventTask;
  if (interruptPending()) xTaskNotifyGive(eventTask);
  return true;
}

// Delete the event task while holding the bus lock, so it never dies in
// the middle of a transfer.
void CYPD3177::stopEventTask() {
  if (!eventTask) return;
  if (notifyTask == eventTask) notifyTask = nullptr;
  Lock l(this);  // don't kill it while it holds the bus
  vTaskDelete(eventTask);
  eventTask = nullptr;
}
#endif

// ---- I2C
// ----------------------------------------------------------------------
// Probe by reading DEVICE_MODE.
bool CYPD3177::isConnected() {
  uint8_t m;
  return readReg(REG_DEVICE_MODE, &m, 1);
}

// Read len bytes from HPI address reg: write the 16-bit address (LSB
// first), repeated start, read. Split into 32-byte chunks, each with its
// own address, so any Wire buffer size works.
// reg: start address; buf: destination; len: byte count.
bool CYPD3177::readReg(uint16_t reg, void *buf, size_t len) {
  Lock l(this);
  uint8_t *p = (uint8_t *)buf;
  while (len) {
    size_t n = len > I2C_CHUNK ? I2C_CHUNK : len;
    w->beginTransmission(addr);
    w->write(reg & 0xFF);
    w->write(reg >> 8);
    if (w->endTransmission(false) != 0) return false;
    if (w->requestFrom(addr, (uint8_t)n) != n) return false;
    for (size_t i = 0; i < n; i++) p[i] = w->read();
    p += n;
    reg += n;
    len -= n;
  }
  return true;
}

// Write len bytes to HPI address reg, 30 data bytes per transaction.
// Command registers (<= 4 bytes) always go in one transaction, as the chip
// requires. reg: start address; buf: data; len: byte count (0 allowed).
bool CYPD3177::writeReg(uint16_t reg, const void *buf, size_t len) {
  Lock l(this);
  // Command registers are at most 4 bytes and go in one transaction; data
  // memory is chunked.
  const uint8_t *p = (const uint8_t *)buf;
  do {
    size_t n = len > I2C_CHUNK - 2 ? I2C_CHUNK - 2 : len;
    w->beginTransmission(addr);
    w->write(reg & 0xFF);
    w->write(reg >> 8);
    if (n) w->write(p, n);
    if (w->endTransmission() != 0) return false;
    p += n;
    reg += n;
    len -= n;
  } while (len);
  return true;
}

// Check for queued responses. With an INT pin, a high pin means nothing is
// queued (no I2C). The ISR flag is cleared first, so an edge after this
// check is not lost.
// intr: receives INTERRUPT bits (bit0 device, bit1 PD port).
// Returns true if either bit is set.
bool CYPD3177::pending(uint8_t &intr) {
  if (intPin >= 0) {
    // Clear the flag before looking: an edge after this sets it again.
    irqFlag = false;
    if (digitalRead(intPin) == HIGH) return false;
  }
  if (!readReg(REG_INTERRUPT, &intr, 1)) return false;
  intr &= 3;
  return intr != 0;
}

// Read one queued response: header from DEV_RESPONSE or PD_RESPONSE, then
// up to sizeof(data) bytes of the read data memory, then clear its
// INTERRUPT bit (which pops the queue). Waits 60 us with an INT pin because
// the chip re-asserts INTR 50 us after a clear.
// device: read DEV_RESPONSE (else PD_RESPONSE); e: filled in.
bool CYPD3177::readEvent(bool device, Event &e) {
  uint8_t hdr[4] = {0};
  if (!readReg(device ? REG_DEV_RESPONSE : REG_PD_RESPONSE, hdr,
               device ? 2 : 4))
    return false;
  e.code = hdr[0];
  e.async = hdr[0] & 0x80;
  e.device = device;
  uint16_t len =
      device ? hdr[1] : (hdr[1] ? hdr[1] : (uint16_t)(hdr[2] | hdr[3] << 8));
  e.length = len > sizeof e.data ? sizeof e.data : len;
  if (e.length && !readReg(REG_READ_DATA_MEM, e.data, e.length)) e.length = 0;
  uint8_t clr = device ? 1 : 2;  // reading done: pop the queue entry
  writeReg(REG_INTERRUPT, &clr, 1);
  if (intPin >= 0)
    delayMicroseconds(60);  // INTR is re-asserted 50 us after a clear
  return true;
}

// Update the driver's state from a response/event (source caps cache,
// contract event, detach, event mask restore after reset) and pass it to
// the user's onEvent() handler. e: the event.
void CYPD3177::handle(const Event &e) {
  if (!e.async) lastResp = e.code;
  switch (e.code) {
    case EVT_SOURCE_CAPS:
      if (e.length >= 8) {
        srcCount = (e.length - 4) / 4;
        if (srcCount > MAX_PDOS) srcCount = MAX_PDOS;
        for (uint8_t i = 0; i < srcCount; i++)
          srcPdos[i] = le32(e.data + 4 + 4 * i);
        srcCapsMillis = millis() | 1;
      }
      break;
    case EVT_CONTRACT_DONE:
      contractEvt = e;
      contractSeen = true;
      break;
    case EVT_DISCONNECTED: srcCount = 0; break;
    case EVT_RESET_COMPLETE:
      // the chip forgets its event mask on reset
      if (evMask) {
        uint8_t b[4];
        put32(b, evMask);
        writeReg(REG_EVENT_MASK, b,
                 4);  // its SUCCESS response is consumed by the next poll()
      }
      break;
  }
  if (userHandler) userHandler(e);
}

// Read every queued response/event. Returns at once when the interrupt
// says nothing is pending. Bounded to 32 rounds so a stuck INT line cannot
// hang the caller.
void CYPD3177::poll() {
  if (irqOn && !irqFlag && digitalRead(intPin) == HIGH) return;  // no work
  Lock l(this);
  uint8_t intr;
  for (int guard = 0; guard < 32 && pending(intr); guard++) {
    Event e;
    if ((intr & 1) && readEvent(true, e)) handle(e);
    if ((intr & 2) && readEvent(false, e)) handle(e);
  }
}

// Wait for a command response (wantAsync = false: first non-event
// response from either register) or for the async event wantCode. Every
// event read on the way is handled normally.
// out: receives the matching event; timeoutMs: give-up time.
bool CYPD3177::waitFor(bool /*device*/, bool wantAsync, uint8_t wantCode,
                       Event *out, uint32_t timeoutMs) {
  Lock l(this);
  uint32_t t0 = millis();
  do {
    uint8_t intr;
    if (pending(intr)) {
      for (int r = 0; r < 2; r++) {
        if (!(intr & (r ? 2 : 1))) continue;
        Event e;
        if (!readEvent(r == 0, e)) continue;
        handle(e);
        bool match = wantAsync ? (e.async && e.code == wantCode) : !e.async;
        if (match) {
          if (out) *out = e;
          return true;
        }
      }
    } else {
      delay(1);
    }
  } while (millis() - t0 < timeoutMs);
  return false;
}

// Flush stale events, write the command register, wait for its response.
// reg, buf, len: register and data; portCommand: response expected in
// PD_RESPONSE; timeoutMs: give-up time. Returns the code.
uint8_t CYPD3177::command(uint16_t reg, const void *buf, size_t len,
                          bool portCommand, uint32_t timeoutMs) {
  Lock l(this);
  poll();  // flush stale events so the next response is ours
  if (!writeReg(reg, buf, len)) return lastResp = RESP_I2C_ERROR;
  Event e;
  if (!waitFor(!portCommand, false, 0, &e, timeoutMs))
    return lastResp = RESP_TIMEOUT;
  return lastResp = e.code;
}

// Write a one-byte signature ('E', 'D', 'R', 0x01) to a port command
// register. reg: register; sig: byte.
uint8_t CYPD3177::signatureCommand(uint16_t reg, uint8_t sig) {
  return command(reg, &sig, 1, true);
}

// ============================================================================
// Status
// ============================================================================
// Read DEVICE_MODE (0 on error).
uint8_t CYPD3177::deviceMode() {
  uint8_t v = 0;
  readReg(REG_DEVICE_MODE, &v, 1);
  return v;
}

// Read SILICON_ID (0 on error).
uint16_t CYPD3177::siliconId() {
  uint8_t b[2] = {0};
  readReg(REG_SILICON_ID, b, 2);
  return b[0] | b[1] << 8;
}

// Decode TYPE_C_STATUS: bit0 attached, bit1 CC2, bits 4:2 partner type,
// bits 7:6 Rp current. s: filled in.
bool CYPD3177::typeCStatus(TypeCStatus &s) {
  uint8_t v;
  if (!readReg(REG_TYPE_C_STATUS, &v, 1)) return false;
  s.raw = v;
  s.connected = v & 1;
  s.cc2 = v >> 1 & 1;
  s.attached = v >> 2 & 7;
  static const uint16_t rp[] = {900, 1500, 3000, 0};
  s.rpCurrentMa = rp[v >> 6];
  return true;
}

// Decode PD_STATUS: bit6 DFP, bit10 contract, bit14 SinkTxNG, bit15
// PE ready, 17:16 our PD rev, 18 partner PD3, 19 unchunked. s: filled in.
bool CYPD3177::pdStatus(PdStatus &s) {
  uint8_t b[4];
  if (!readReg(REG_PD_STATUS, b, 4)) return false;
  uint32_t v = le32(b);
  s.raw = v;
  s.dfp = v >> 6 & 1;
  s.contract = v >> 10 & 1;
  s.sinkTxNG = v >> 14 & 1;
  s.peReady = v >> 15 & 1;
  s.ourRev = v >> 16 & 3;
  s.partnerPd3 = v >> 18 & 1;
  s.partnerUnchunked = v >> 19 & 1;
  return true;
}

// BUS_VOLTAGE is in 100 mV units.
uint32_t CYPD3177::busVoltageMv() {
  uint8_t v;
  return readReg(REG_BUS_VOLTAGE, &v, 1) ? v * 100u : 0;
}

// BUS_CURRENT is in 50 mA units [BCR-PLUS].
uint32_t CYPD3177::busCurrentMa() {
  uint8_t v;
  return readReg(REG_BUS_CURRENT, &v, 1) ? v * 50u : 0;
}

// Read and decode CURRENT_PDO. p: filled in.
bool CYPD3177::currentPdo(Pdo &p) {
  uint8_t b[4];
  if (!readReg(REG_CURRENT_PDO, b, 4)) return false;
  p = Pdo::decode(le32(b));
  return true;
}

// Read CURRENT_RDO. rdo: raw value.
bool CYPD3177::currentRdo(uint32_t &rdo) {
  uint8_t b[4];
  if (!readReg(REG_CURRENT_RDO, b, 4)) return false;
  rdo = le32(b);
  return true;
}

// Combine TYPE_C_STATUS, PD_STATUS, BUS_VOLTAGE, CURRENT_PDO and
// CURRENT_RDO. The voltage comes from the PDO for fixed supplies, from the
// RDO for PPS and from the measured VBUS otherwise. c: filled in.
bool CYPD3177::contract(Contract &c) {
  c = Contract();
  TypeCStatus ts;
  PdStatus ps;
  if (!typeCStatus(ts) || !pdStatus(ps)) return false;
  c.attached = ts.connected;
  c.rpCurrentMa = ts.rpCurrentMa;
  c.vbusMv = busVoltageMv();
  c.pd = ps.contract;
  if (c.pd) {
    uint32_t r;
    if (!currentPdo(c.pdo) || !currentRdo(r)) return false;
    c.rdo = Rdo::decode(r, c.pdo.type);
    switch (c.pdo.type) {
      case PDO_FIXED:
        c.mv = c.pdo.maxMv;
        c.ma = c.rdo.opMa;
        break;
      case PDO_PPS:
        c.mv = c.rdo.ppsMv;
        c.ma = c.rdo.opMa;
        break;
      case PDO_BATTERY:
        c.mv = c.vbusMv;
        c.ma = c.vbusMv ? c.rdo.opMa * 1000 / c.vbusMv : 0;
        break;
      default:
        c.mv = c.vbusMv;
        c.ma = c.rdo.opMa;
        break;
    }
  } else if (c.attached) {
    c.mv = 5000;
    c.ma = c.rpCurrentMa;
  }
  return true;
}

// Read EVENT_STATUS [BCR-PLUS]. bits: sticky event bits.
bool CYPD3177::eventStatus(uint32_t &bits) {
  uint8_t b[4];
  if (!readReg(REG_EVENT_STATUS, b, 4)) return false;
  bits = le32(b);
  return true;
}

// Write 1s to EVENT_STATUS to clear [BCR-PLUS]. bits: bits to clear.
bool CYPD3177::clearEventStatus(uint32_t bits) {
  uint8_t b[4];
  put32(b, bits);
  return writeReg(REG_EVENT_STATUS, b, 4);
}

// Read CHARGING_MODE_STATUS [BCR-PLUS] (0 on error).
uint8_t CYPD3177::chargingModeStatus() {
  uint8_t v = 0;
  readReg(REG_CHARGING_MODE_STATUS, &v, 1);
  return v;
}

// ============================================================================
// Source capabilities
// ============================================================================
// Make sure EM_SOURCE_CAPS is enabled, send Get_Source_Cap, then poll
// until handle() has stored a new list (srcCapsMillis changes).
// out, max: destination array; request: send Get_Source_Cap first;
// timeoutMs: wait this long for the list.
int CYPD3177::sourceCapabilities(Pdo *out, int max, bool request,
                                 uint32_t timeoutMs) {
  if (request) {
    if (!(evMask & EM_SOURCE_CAPS) &&
        setEventMask(evMask | EM_SOURCE_CAPS) != RESP_SUCCESS)
      return 0;
    uint32_t before = srcCapsMillis;
    uint8_t r = pdControl(PDC_GET_SOURCE_CAP, 500);
    if (r != RESP_SUCCESS) return 0;
    uint32_t t0 = millis();
    while (srcCapsMillis == before && millis() - t0 < timeoutMs) {
      poll();
      delay(2);
    }
    if (srcCapsMillis == before) return 0;
  } else {
    poll();
  }
  return cachedSourceCapabilities(out, max);
}

// Decode the stored source PDOs into out (up to max).
int CYPD3177::cachedSourceCapabilities(Pdo *out, int max) const {
  int n = srcCount < max ? srcCount : max;
  for (int i = 0; i < n; i++) out[i] = Pdo::decode(srcPdos[i]);
  return n;
}

// Largest maxMv in the stored source PDOs.
uint32_t CYPD3177::maxSourceVoltageMv() const {
  uint32_t m = 0;
  for (int i = 0; i < srcCount; i++) {
    Pdo p = Pdo::decode(srcPdos[i]);
    if (p.type != PDO_UNKNOWN && p.maxMv > m) m = p.maxMv;
  }
  return m;
}

// Largest current among stored PDOs covering atMv (0 = all). Power-limited
// PDOs are converted with the voltage. atMv: voltage of interest.
uint32_t CYPD3177::maxSourceCurrentMa(uint32_t atMv) const {
  uint32_t m = 0;
  for (int i = 0; i < srcCount; i++) {
    Pdo p = Pdo::decode(srcPdos[i]);
    if (atMv && !p.covers(atMv)) continue;
    uint32_t mv = atMv ? atMv : p.maxMv;
    uint32_t ma = (p.type == PDO_BATTERY || p.type == PDO_EPR_AVS)
                      ? (mv ? p.maxMw * 1000 / mv : 0)
                      : p.maxMa;
    if (ma > m) m = ma;
  }
  return m;
}

// Largest maxMw in the stored source PDOs.
uint32_t CYPD3177::maxSourcePowerMw() const {
  uint32_t m = 0;
  for (int i = 0; i < srcCount; i++) {
    Pdo p = Pdo::decode(srcPdos[i]);
    if (p.maxMw > m) m = p.maxMw;
  }
  return m;
}

// ============================================================================
// Sink capabilities / requests
// ============================================================================
// Write "SNKP" + up to 7 PDOs (zero-padded to 32 bytes) into the write
// data memory, then the mask to SELECT_SINK_PDO. Resets contractSeen so
// waitContract() waits for the new contract.
// pdos, count: the list; mask: PDOs to enable (0 = all); unconstrained:
// bit 7 of the mask byte.
uint8_t CYPD3177::setSinkPdos(const uint32_t *pdos, uint8_t count, uint8_t mask,
                              bool unconstrained) {
  if (count < 1 || count > MAX_PDOS) return lastResp = RESP_INVALID_ARGUMENT;
  uint8_t buf[32] = {0};
  memcpy(buf, SNKP_SIGNATURE, 4);
  for (uint8_t i = 0; i < count; i++) put32(buf + 4 + 4 * i, pdos[i]);
  if (!writeReg(REG_WRITE_DATA_MEM, buf, sizeof buf))
    return lastResp = RESP_I2C_ERROR;
  if (!mask) mask = (1u << count) - 1;
  uint8_t m = (mask & 0x7F) | (unconstrained ? 0x80 : 0);
  contractSeen = false;
  return command(REG_SELECT_SINK_PDO, &m, 1, true, 1000);
}

// Erase the "SNKP" signature so SELECT_SINK_PDO only changes the mask of
// the current list. mask: PDOs to enable (0 = resistor defaults);
// unconstrained: bit 7.
uint8_t CYPD3177::setSinkPdoMask(uint8_t mask, bool unconstrained) {
  uint8_t zero[4] = {0};
  if (!writeReg(REG_WRITE_DATA_MEM, zero, 4))
    return lastResp = RESP_I2C_ERROR;  // no "SNKP": mask only
  uint8_t m = (mask & 0x7F) | (unconstrained ? 0x80 : 0);
  contractSeen = false;
  return command(REG_SELECT_SINK_PDO, &m, 1, true, 1000);
}

// Mask 0 without a signature = back to the resistor-set PDOs.
uint8_t CYPD3177::restoreDefaultSinkPdos() {
  return setSinkPdoMask(0);
}

// Sink list [5 V 0.9 A higher-capability, mv/ma], or just [5 V/ma].
// mv, ma: wanted voltage and current.
uint8_t CYPD3177::requestFixed(uint32_t mv, uint32_t ma) {
  if (mv <= 5000) {
    uint32_t p = makeFixedPdo(5000, ma);
    return setSinkPdos(&p, 1);
  }
  uint32_t p[2] = {makeFixedPdo(5000, 900, true), makeFixedPdo(mv, ma)};
  return setSinkPdos(p, 2);
}

// Sink list [5 V 0.9 A, variable minMv..maxMv at ma].
uint8_t CYPD3177::requestRange(uint32_t minMv, uint32_t maxMv, uint32_t ma) {
  uint32_t p[2] = {makeFixedPdo(5000, 900, maxMv > 5000),
                   makeVariablePdo(minMv, maxMv, ma)};
  return setSinkPdos(p, 2);
}

// Pick the highest fixed source PDO <= maxMv with >= minMa (fetching the
// capabilities if needed) and request it at its full current.
// maxMv, minMa: limits; gotMv: receives the chosen voltage.
uint8_t CYPD3177::requestBest(uint32_t maxMv, uint32_t minMa, uint32_t *gotMv) {
  if (!srcCount) {
    Pdo tmp[MAX_PDOS];
    if (!sourceCapabilities(tmp, MAX_PDOS))
      return lastResp = RESP_PD_COMMAND_FAILED;
    delay(300);  // let the re-negotiation that follows Get_Source_Cap finish
    poll();
  }
  int best = -1;
  for (int i = 0; i < srcCount; i++) {
    Pdo p = Pdo::decode(srcPdos[i]);
    if (p.type == PDO_FIXED && p.maxMv <= maxMv && p.maxMa >= minMa &&
        (best < 0 || p.maxMv > Pdo::decode(srcPdos[best]).maxMv))
      best = i;
  }
  if (best < 0) return lastResp = RESP_INVALID_ARGUMENT;
  Pdo p = Pdo::decode(srcPdos[best]);
  if (gotMv) *gotMv = p.maxMv;
  return requestFixed(p.maxMv, p.maxMa);
}

// Write a raw RDO to SINK_RDO_REQUEST [BCR-PLUS]. rdo: the request.
uint8_t CYPD3177::sendRequest(uint32_t rdo) {
  uint8_t b[4];
  put32(b, rdo);
  contractSeen = false;
  return command(REG_SINK_RDO_REQUEST, b, 4, true, 1000);
}

// Find a PPS APDO covering mv with >= ma, advertise a matching PPS sink
// capability, wait for that contract, then send the PPS RDO.
// mv: output voltage; ma: current.
uint8_t CYPD3177::requestPps(uint32_t mv, uint32_t ma) {
  int pos = -1;
  Pdo pps;
  for (int i = 0; i < srcCount; i++) {
    Pdo p = Pdo::decode(srcPdos[i]);
    if (p.type == PDO_PPS && p.covers(mv) && p.maxMa >= ma) {
      pos = i + 1;
      pps = p;
      break;
    }
  }
  if (pos < 0) return lastResp = RESP_INVALID_ARGUMENT;
  // Advertise a matching PPS sink capability first (SINK_RDO_REQUEST needs a
  // non-zero sink mask).
  uint32_t sink[2] = {makeFixedPdo(5000, 900, true),
                      makePpsPdo(pps.minMv, pps.maxMv, ma)};
  uint8_t r = setSinkPdos(sink, 2);
  if (r != RESP_SUCCESS) return r;
  Contract c;
  waitContract(c, 3000);
  return sendRequest(makePpsRdo(pos, mv, ma));
}

// Poll until a contract event arrives (or timeout), then read the
// contract. c: filled in; timeoutMs: give-up time. Returns the event's
// success bit.
bool CYPD3177::waitContract(Contract &c, uint32_t timeoutMs) {
  uint32_t t0 = millis();
  while (!contractSeen && millis() - t0 < timeoutMs) {
    poll();
    delay(2);
  }
  delay(20);
  contract(c);
  return contractSeen && contractEvt.length >= 1 && (contractEvt.data[0] & 1);
}

// ============================================================================
// PD messages
// ============================================================================
// Write a PD_CONTROL command. cmd: PdControl; timeoutMs: response wait.
uint8_t CYPD3177::pdControl(PdControl cmd, uint32_t timeoutMs) {
  uint8_t c = cmd;
  return command(REG_PD_CONTROL, &c, 1, true, timeoutMs);
}

// Put the objects in the write data memory (little-endian), then write
// DM_CONTROL: byte0 = SOP | pd3 << 2 | extended << 3 | len[9:8] << 6,
// byte1 = len[7:0] (bytes). objects, count: message body; sop: 0/1/2.
uint8_t CYPD3177::sendDataMessage(const uint32_t *objects, uint8_t count,
                                  uint8_t sop, bool pd3, bool extended) {
  uint8_t buf[4 * 8];
  if (count > 7) return lastResp = RESP_INVALID_ARGUMENT;
  for (uint8_t i = 0; i < count; i++) put32(buf + 4 * i, objects[i]);
  if (count && !writeReg(REG_WRITE_DATA_MEM, buf, 4 * count))
    return lastResp = RESP_I2C_ERROR;
  uint16_t len = 4 * count;
  uint8_t ctl[2] = {
      (uint8_t)((sop & 3) | pd3 << 2 | extended << 3 | ((len >> 8) & 3) << 6),
      (uint8_t)len};
  return command(REG_DM_CONTROL, ctl, 2, true, 1000);
}

// ============================================================================
// Protection, FETs [BCR-PLUS registers]
// ============================================================================
// Write FAULT_PIN_MASK [BCR-PLUS]. mask: bit0 mismatch .. bit3 OTP.
uint8_t CYPD3177::setFaultPinMask(uint8_t mask) {
  return command(REG_FAULT_PIN_MASK, &mask, 1, true);
}

// OVP_CONFIG = {'C' or 'D', threshold %, debounce us, 0} [BCR-PLUS].
uint8_t CYPD3177::setOvp(bool enable, uint8_t thresholdPct,
                         uint8_t debounceUs) {
  uint8_t b[4] = {(uint8_t)(enable ? 'C' : 'D'), thresholdPct, debounceUs, 0};
  return command(REG_OVP_CONFIG, b, 4, true);
}

// OCP_CONFIG = {'C' or 'D', threshold %, debounce ms, retries}
// [BCR-PLUS].
uint8_t CYPD3177::setOcp(bool enable, uint8_t thresholdPct, uint8_t debounceMs,
                         uint8_t retries) {
  uint8_t b[4] = {(uint8_t)(enable ? 'C' : 'D'), thresholdPct, debounceMs,
                  retries};
  return command(REG_OCP_CONFIG, b, 4, true);
}

// OTP_CONFIG = {'C' or 'D', threshold C, debounce ms, 0} [BCR-PLUS].
uint8_t CYPD3177::setOtp(bool enable, uint8_t thresholdC, uint8_t debounceMs) {
  uint8_t b[4] = {(uint8_t)(enable ? 'C' : 'D'), thresholdC, debounceMs, 0};
  return command(REG_OTP_CONFIG, b, 4, true);
}

// SNK_FET_CONTROL 'E' (enable) or 'D' (disable) [BCR-PLUS].
uint8_t CYPD3177::setSinkFet(bool enable) {
  return signatureCommand(REG_SNK_FET_CONTROL, enable ? 'E' : 'D');
}
// SNK_FET_DISABLE 'D' (disable) or 'R' (default) [BCR-PLUS].
uint8_t CYPD3177::sinkFetDisableOnLowCurrent(bool disable) {
  return signatureCommand(REG_SNK_FET_DISABLE, disable ? 'D' : 'R');
}
// SAFE_PWR_CONTROL 'E' or 'D' [BCR-PLUS].
uint8_t CYPD3177::setSafePower(bool enable) {
  return signatureCommand(REG_SAFE_PWR_CONTROL, enable ? 'E' : 'D');
}
// CHARGING_MODE_DISABLE = 0x01 [BCR-PLUS].
uint8_t CYPD3177::disableLegacyCharging() {
  return signatureCommand(REG_CHARGING_MODE_DISABLE, 0x01);
}

// ============================================================================
// Events and reset
// ============================================================================
// Write EVENT_MASK (response in DEV_RESPONSE) and remember it so it can be
// restored after a chip reset. mask: EventMask bits.
uint8_t CYPD3177::setEventMask(uint32_t mask) {
  uint8_t b[4];
  put32(b, mask);
  uint8_t r = command(REG_EVENT_MASK, b, 4, false);
  if (r == RESP_SUCCESS) evMask = mask;
  return r;
}

// RESET = {'R', 0}: reset the I2C block only.
uint8_t CYPD3177::resetI2C() {
  uint8_t b[2] = {'R', 0};
  return command(REG_RESET, b, 2, false);
}

// RESET = {'R', 1}, then wait up to 2 s for EVT_RESET_COMPLETE. handle()
// writes the event mask back when that event arrives.
uint8_t CYPD3177::resetDevice() {
  Lock l(this);
  uint8_t b[2] = {'R', 1};
  poll();
  if (!writeReg(REG_RESET, b, 2)) return lastResp = RESP_I2C_ERROR;
  delay(50);
  Event e;
  // RESET_COMPLETE arrives as a device event; handle() restores the event mask.
  if (!waitFor(true, true, EVT_RESET_COMPLETE, &e, 2000))
    return lastResp = RESP_TIMEOUT;
  return lastResp = EVT_RESET_COMPLETE;
}

}  // namespace cypd
