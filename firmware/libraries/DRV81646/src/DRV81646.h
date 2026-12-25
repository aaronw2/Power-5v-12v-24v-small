/// @file DRV81646.h
/// @brief Arduino driver for the TI DRV81646 quad low-side switch in SPI
/// mode, as a single device or a daisy chain of up to 8.
///
/// Datasheet: TI SLVSI23A (DRV81646, Dec 2025), sections 6.3-6.4.
///
/// SPI frame, 8 bits per device, MSB first, SPI mode 1:
///   SDI: CH4 CH3 CH2 CH1 R/W P2 P1 P0
///        P2 = B7^B6^B5, P1 = B6^B5^B4, P0 = B5^B4^B3
///   SDO: FAULT4 CH4 FAULT3 CH3 FAULT2 CH2 FAULT1 CH1
/// SPISTAT is SDO between nSCS falling and the first SCLK. It equals
/// SDI AND NOT(error in the previous frame). The datasheet's worked parity
/// example (0x9C) is wrong; the formula and TI's EVM code give 0x9E, which
/// this driver sends.
///
/// Daisy chain: device 0 is the one whose SDI is driven by the MCU. The first
/// byte clocked out goes to the LAST device, and the first byte clocked in
/// comes from the LAST device; the driver handles this. Channels are numbered
/// 0 .. 4 * devices - 1: channel c is OUT((c % 4) + 1) of device c / 4.
///
/// The device only answers while VM is above UVLO. Faults latch until the
/// end of the next valid frame, so each read reports a fault once.
///
/// MIT licence.
#pragma once
#include <Arduino.h>
#include <SPI.h>

/// DRV81646 chain driver. One object per nSCS line.
class DRV81646 {
 public:
  static constexpr uint8_t MAX_DEVICES = 8;  ///< longest supported chain

  /// Result of a read (or of the read after a write).
  struct Status {
    bool ok = false;          ///< transfer was done
    bool spiStat = false;     ///< true = previous frame received correctly
    bool noResponse = false;  ///< every byte 0xFF: VM below UVLO / no device
    uint32_t state = 0;       ///< bit c = channel c output is on
    uint32_t fault = 0;       ///< bit c = fault on channel c since last frame
    uint8_t raw[MAX_DEVICES] = {0};  ///< response byte of device i
  };

  /// Start with hardware SPI. The SPI bus must already be started
  /// (SPI.begin(...)). Outputs are not changed: call allOff() if needed.
  /// @param csPin GPIO for nSCS (shared by the chain).
  /// @param devices number of daisy-chained devices, 1..8.
  /// @param spi SPI bus.
  /// @param hz SCLK frequency, limited to 2 MHz (tSCLK >= 500 ns).
  /// @param misoPin GPIO of MISO, read before the first clock to get
  ///   SPISTAT; -1 = don't (Status::spiStat is then always true).
  /// @param nFaultPin GPIO wired to nFAULT, or -1.
  /// @return false if devices is out of range.
  bool begin(uint8_t csPin, uint8_t devices = 1, SPIClass &spi = SPI,
             uint32_t hz = 1000000, int misoPin = MISO, int nFaultPin = -1);

  /// Start with bit-banged SPI on any pins. SDI is held high in the SPISTAT
  /// window, so SPISTAT is always exact.
  /// @param csPin nSCS.
  /// @param sckPin SCLK.
  /// @param mosiPin SDI of device 0.
  /// @param misoPin SDO of the last device (open drain, needs a pull-up).
  /// @param devices number of daisy-chained devices, 1..8.
  /// @param nFaultPin nFAULT GPIO, or -1.
  /// @param halfPeriodUs half SCLK period in microseconds (>= 1).
  /// @return false if devices is out of range.
  bool beginSoftware(uint8_t csPin, uint8_t sckPin, uint8_t mosiPin,
                     uint8_t misoPin, uint8_t devices = 1, int nFaultPin = -1,
                     uint8_t halfPeriodUs = 1);

  /// Detach the nFAULT interrupt.
  void end();

  /// @return number of devices in the chain.
  uint8_t devices() const { return nDev; }

  /// @return number of channels (4 per device).
  uint8_t channels() const { return 4 * nDev; }

  // -- Outputs
  // ------------------------------------------------------------------

  /// Set every channel at once.
  /// @param outputs bit c = channel c on.
  /// @param st if not null, a read follows: st->spiStat tells whether the
  ///   write was accepted (parity OK) and st->state shows the result.
  /// @return false if the transfer could not be done.
  bool write(uint32_t outputs, Status *st = nullptr);

  /// Switch one channel; the others keep their commanded state.
  /// @param channel 0 .. channels() - 1.
  /// @param on new state.
  /// @param st optional status after the write (see write()).
  /// @return false if channel is out of range or the transfer failed.
  bool set(uint8_t channel, bool on, Status *st = nullptr);

  /// Set the four channels of one device.
  /// @param device 0 .. devices() - 1.
  /// @param nibble bit 0 = OUT1 .. bit 3 = OUT4.
  /// @param st optional status after the write (see write()).
  /// @return false if device is out of range or the transfer failed.
  bool setDevice(uint8_t device, uint8_t nibble, Status *st = nullptr);

  /// Turn every channel off.
  /// @param st optional status after the write.
  bool allOff(Status *st = nullptr) { return write(0, st); }

  /// @return the outputs last written (bit c = channel c).
  uint32_t commanded() const { return cmd; }

  /// Turn a channel on for a time, then off. Blocks for ms.
  /// @param channel 0-based channel.
  /// @param ms on time in milliseconds.
  /// @return false if channel is out of range.
  bool pulse(uint8_t channel, uint32_t ms);

  // -- Status
  // ---------------------------------------------------------------------

  /// Read channel states and faults without changing the outputs.
  /// @param st filled in.
  /// @return false if the transfer could not be done.
  bool read(Status &st);

  /// @param channel 0-based channel.
  /// @param st status from read()/write().
  /// @return true if the channel output is on.
  bool isOn(uint8_t channel, const Status &st) const {
    return st.state >> channel & 1;
  }

  /// @param channel 0-based channel.
  /// @param st status from read()/write().
  /// @return true if the channel reported a fault (thermal shutdown or
  ///   current-limit cut-off).
  bool hasFault(uint8_t channel, const Status &st) const {
    return st.fault >> channel & 1;
  }

  /// Self-test one output with its load attached: switch it on alone for
  /// ms, check that it reads on with no fault and nFAULT high, switch all
  /// off and check that it reads off.
  /// @param channel 0-based channel.
  /// @param ms on time.
  /// @param onStatus if not null, receives the status read while on.
  /// @return true if every check passed.
  bool checkChannel(uint8_t channel, uint32_t ms, Status *onStatus = nullptr);

  /// Check SPI error reporting: send a frame with wrong parity (outputs
  /// unchanged), then check that the next frame reports SPISTAT = 0 and the
  /// one after SPISTAT = 1.
  /// @return true if the parity error was detected.
  bool testParityDetection();

  // -- nFAULT (open drain, shared by the chain, low = fault)
  // -------------------- nFAULT is also low for up to 30 us after VM comes up
  // (tnFAULT_VALID).

  /// @return true if nFAULT is low (false if no pin was given).
  bool faultPinActive() const;

  /// Attach a falling-edge interrupt to nFAULT that sets a flag.
  /// @return false if there is no pin or it cannot interrupt.
  bool enableFaultInterrupt();

  /// Detach the nFAULT interrupt.
  void disableFaultInterrupt();

  /// @return true if the interrupt fired since clearFaultPending().
  bool faultPending() const { return faultFlag; }

  /// Clear the flag set by the interrupt.
  void clearFaultPending() { faultFlag = false; }

  /// @return number of nFAULT interrupts.
  uint32_t faultCount() const { return faultIrqCount; }

  /// Set a function to run inside the nFAULT ISR. Keep it short: no SPI, no
  /// Serial. On ESP32 it must be IRAM_ATTR.
  /// @param isrCallback function, or nullptr to remove.
  /// @param arg value passed to the function.
  void onFault(void (*isrCallback)(void *arg), void *arg = nullptr);

  // -- Low level
  // --------------------------------------------------------------------

  /// Build one SDI byte with parity.
  /// @param nibble outputs, bit 0 = OUT1.
  /// @param write true = R/W 1 (apply), false = read only.
  /// @param badParity make the parity wrong on purpose (for testing).
  /// @return the 8-bit frame.
  static uint8_t frame(uint8_t nibble, bool write, bool badParity = false);

  /// Extract the output states from a response byte.
  /// @param raw response byte.
  /// @return bit 0 = OUT1 .. bit 3 = OUT4.
  static uint8_t decodeState(uint8_t raw);

  /// Extract the fault bits from a response byte.
  /// @param raw response byte.
  /// @return bit 0 = FAULT1 .. bit 3 = FAULT4.
  static uint8_t decodeFault(uint8_t raw);

  /// One nSCS frame through the whole chain.
  /// @param tx one byte per device, tx[0] for device 0 (use frame()).
  /// @param rx receives one response byte per device, rx[0] = device 0.
  /// @param spiStat receives SPISTAT sampled before the first clock.
  /// @return false if begin() was not called.
  bool transfer(const uint8_t *tx, uint8_t *rx, bool &spiStat);

  /// Internal: called from the interrupt handler.
  void isrEntry();

 private:
  SPIClass *spi = nullptr;  // hardware SPI bus
  SPISettings settings;     // clock, MSB first, mode 1
  bool soft = false;        // bit-banged
  int cs = -1, sck = -1, mosi = -1, miso = -1, nFault = -1;  // pins
  uint8_t half = 1;                     // soft SPI half period (us)
  uint8_t nDev = 1;                     // chain length
  uint32_t cmd = 0;                     // outputs last written
  volatile bool faultFlag = false;      // set by the ISR
  volatile uint32_t faultIrqCount = 0;  // ISR calls
  bool irqOn = false;                   // interrupt attached
  void (*isrCb)(void *) = nullptr;      // user ISR callback
  void *isrArg = nullptr;               // its argument
  static void isrThunk(void *self);     // attachInterruptArg() target
  // Bit-bang one byte (mode 1). out: byte to send; returns byte received.
  uint8_t softByte(uint8_t out);
  // Build a Status from responses. st: output; rx: responses; spiStat.
  void fill(Status &st, const uint8_t *rx, bool spiStat) const;
};
