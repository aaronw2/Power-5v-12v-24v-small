/// @file TPS55289.h
/// @brief Arduino driver for the TI TPS55289 / TPS55289-Q1 buck-boost
/// converter with I2C.
///
/// Datasheet: TI TPS55289-Q1, SLVSGT5 (December 2023), section 7 (registers
/// 0x00-0x07).
///
/// I2C address 0x74 (MODE pin high) or 0x75 (MODE pin low). The interface
/// only runs while EN/UVLO is high, and taking EN low resets every register.
/// The output is always off after that, until output(true) sets the OE bit.
///
/// MIT licence.
#pragma once
#include <Arduino.h>
#include <Wire.h>

/// TPS55289 driver. One object per device.
class TPS55289 {
 public:
  static constexpr uint8_t DEFAULT_ADDRESS = 0x74;  ///< MODE pin high
  static constexpr uint8_t ALT_ADDRESS = 0x75;      ///< MODE pin low
  static constexpr uint32_t MIN_MV = 800;           ///< lowest output voltage

  /// Register addresses.
  enum Reg : uint8_t {
    REG_REF_LSB = 0x00,     ///< reference voltage, low byte (write first)
    REG_REF_MSB = 0x01,     ///< reference voltage, high bits
    REG_IOUT_LIMIT = 0x02,  ///< output current limit
    REG_VOUT_SR = 0x03,     ///< output slew rate, overcurrent delay
    REG_VOUT_FS = 0x04,     ///< feedback source and ratio
    REG_CDC = 0x05,         ///< fault masks, cable compensation
    REG_MODE = 0x06,        ///< output enable and operating mode
    REG_STATUS = 0x07,      ///< fault flags (reading clears them)
  };

  /// STATUS register fault bits. They stay set until the register is read.
  enum StatusBit : uint8_t {
    ST_SCP = 0x80,  ///< output short circuit
    ST_OCP = 0x40,  ///< output current reached its limit
    ST_OVP = 0x20,  ///< output overvoltage
  };

  /// Operating mode, bits 1:0 of the STATUS register.
  enum Operation : uint8_t { BOOST = 0, BUCK = 1, BUCK_BOOST = 2 };

  /// Internal feedback ratio. It sets the highest voltage and the step size.
  enum Range : uint8_t {
    RANGE_5V = 0,   ///< 0.8-5 V in 2.5 mV steps
    RANGE_10V = 1,  ///< 0.8-10 V in 5 mV steps
    RANGE_15V = 2,  ///< 0.8-15 V in 7.5 mV steps
    RANGE_20V = 3,  ///< 0.8-20 V in 10 mV steps (reset default)
  };

  /// Slew rate of output voltage changes.
  enum Slew : uint8_t {
    SLEW_1_25MV_US = 0,  ///< 1.25 mV/us
    SLEW_2_5MV_US = 1,   ///< 2.5 mV/us (reset default)
    SLEW_5MV_US = 2,     ///< 5 mV/us
    SLEW_10MV_US = 3,    ///< 10 mV/us
  };

  /// How long the output may stay over the current limit before the device
  /// starts limiting it.
  enum OcpDelay : uint8_t {
    OCP_128US = 0,  ///< 128 us (reset default)
    OCP_3MS = 1,    ///< 3.072 ms
    OCP_6MS = 2,    ///< 6.144 ms
    OCP_12MS = 3,   ///< 12.288 ms
  };

  /// Raw register values, from readAll().
  struct Registers {
    uint16_t ref;       ///< REG_REF_MSB << 8 | REG_REF_LSB
    uint8_t ioutLimit;  ///< REG_IOUT_LIMIT
    uint8_t voutSr;     ///< REG_VOUT_SR
    uint8_t voutFs;     ///< REG_VOUT_FS
    uint8_t cdc;        ///< REG_CDC
    uint8_t mode;       ///< REG_MODE
  };

  /// Start the driver. The EN pin keeps its current level.
  /// @param wire I2C bus, already started.
  /// @param address DEFAULT_ADDRESS or ALT_ADDRESS (MODE pin).
  /// @param enPin GPIO driving EN/UVLO, or -1 if not controlled.
  /// @param intPin GPIO wired to FB/INT (open drain, low = fault), or -1.
  ///        Set as a plain input: FB/INT needs a pull-up to the chip's VCC
  ///        (not the MCU's), as its pin may not go 0.3 V above VCC.
  /// @return false if the device is enabled but does not answer.
  bool begin(TwoWire &wire = Wire, uint8_t address = DEFAULT_ADDRESS,
             int enPin = -1, int intPin = -1);

  /// Detach the FB/INT interrupt.
  void end();

  /// @return true if the device acknowledges its address.
  bool isConnected();

  // -- Enable

  /// Drive EN/UVLO. When enabling, wait for the I2C interface and, if asked,
  /// write back every register set through this driver. The output itself
  /// stays off until output(true).
  /// @param on true = enable, false = shut down (resets the registers).
  /// @param readyMs how long to wait for the interface.
  /// @param restoreSettings rewrite the registers set earlier, except OE.
  /// @return false if there is no EN pin, or the device did not answer.
  bool enable(bool on, uint32_t readyMs = 10, bool restoreSettings = true);

  /// @return the EN state last set (true if no EN pin).
  bool isEnabled() const { return enabled; }

  /// Switch the converter output on or off (OE bit). Set the voltage and the
  /// current limit first: the reset default is 5 V.
  /// @return false on I2C error.
  bool output(bool on);

  /// @return true if the OE bit is set, false if not or on I2C error.
  bool outputOn();

  // -- Output voltage

  /// Choose the internal feedback ratio. Only allowed while the output is
  /// off, because the same REF value gives another voltage in every range.
  /// Call setVoltage() afterwards.
  /// @return false if the output is on, or on I2C error.
  bool setRange(Range r);

  /// Set the output voltage in the present range, rounded to its nearest
  /// step. Applied at once, ramping at the slew rate, if the output is on.
  /// @param mv MIN_MV up to maxMv() of the range.
  /// @return false if out of range, if external feedback is selected, or on
  ///   I2C error.
  bool setVoltage(uint32_t mv);

  /// @return the voltage setting in mV (not a measurement), 0 if external
  ///   feedback is selected, -1 on I2C error.
  int32_t voltageSetting();

  /// @return the highest voltage of a range in mV.
  static uint32_t maxMv(Range r) { return 5000UL * ((r & 3) + 1); }

  /// Use an external divider on FB/INT instead of the internal one. FB/INT
  /// is then an input, so there is no fault output. Only allowed while the
  /// output is off.
  bool setExternalFeedback(bool external);

  /// @param s slew rate of voltage changes.
  bool setSlewRate(Slew s);

  // -- Output current

  /// Set and switch on the output current limit, rounded down to a step of
  /// 0.5 mV across the sense resistor (ISP-ISN).
  /// @param ma limit in mA.
  /// @param senseMohm sense resistor in milliohms.
  /// @return false if the limit is outside 0.5-63.5 mV across the resistor,
  ///   or on I2C error.
  bool setCurrentLimit(uint32_t ma, float senseMohm);

  /// Switch the output current limit off. The inductor current limit (ILIM
  /// pin) still works.
  bool disableCurrentLimit();

  /// @param senseMohm sense resistor in milliohms.
  /// @return the limit in mA, 0 if it is off, -1 on I2C error.
  int32_t currentLimitMa(float senseMohm);

  /// @param d time over the limit before it acts.
  bool setOcpDelay(OcpDelay d);

  /// Raise the output voltage with the load, to make up for the drop in a
  /// cable. This selects the internal compensation.
  /// @param tenths 0..7: rise in 0.1 V at 50 mV across the sense resistor.
  bool setCableCompensation(uint8_t tenths);

  // -- Configuration

  /// Light-load mode. PFM (default) saves power; FPWM keeps the frequency
  /// fixed and the ripple low.
  bool setForcedPwm(bool on);

  /// Double the switching frequency in buck-boost mode (VIN close to VOUT).
  bool setFrequencyDoubling(bool on);

  /// Retry after a short circuit instead of limiting without a pause.
  /// On is the reset default.
  bool setHiccup(bool on);

  /// Discharge the output with 100 mA while the OE bit is off.
  bool setDischarge(bool on);

  /// Discharge the output with 100 mA now, so a lower setting is reached
  /// sooner in PFM. TI advises 10 ms at most above 10 V (heat), so switch it
  /// off again yourself.
  bool setForceDischarge(bool on);

  /// Choose which faults pull FB/INT low. All three do by default.
  /// @param bits StatusBit flags to report.
  bool setFaultMask(uint8_t bits);

  // -- State and faults

  /// Read the STATUS register. This clears the fault flags; a fault that is
  /// still there sets its flag again.
  /// @return StatusBit flags and the Operation bits, -1 on I2C error.
  int status();

  /// @param status value from status().
  /// @return the set flags as text, e.g. "short circuit", or "ok".
  static String statusString(uint8_t status);

  /// @param status value from status().
  /// @return "boost", "buck", "buck-boost" or "-". Only valid while the
  ///   output is on.
  static const char *operationName(uint8_t status);

  /// Read registers 0x00-0x06. STATUS is left out, because reading it clears
  /// the flags.
  /// @return false on I2C error.
  bool readAll(Registers &r);

  // -- FB/INT pin

  /// @return true if FB/INT is low (false if no pin was given).
  bool faultPinActive() const;

  /// Attach a falling-edge interrupt to FB/INT that sets a flag. Attach it
  /// after enable(), since the pin can be low while the device is off.
  /// @return false if there is no pin or it cannot interrupt.
  bool enableFaultInterrupt();

  /// Detach the FB/INT interrupt.
  void disableFaultInterrupt();

  /// @return true if the interrupt fired since clearFaultPending().
  bool faultPending() const { return faultFlag; }

  /// Clear the flag set by the interrupt.
  void clearFaultPending() { faultFlag = false; }

  /// @return number of FB/INT interrupts.
  uint32_t faultCount() const { return faultIrqCount; }

  /// Set a function to run inside the ISR. Keep it short: no I2C, no Serial.
  /// On ESP32 it must be IRAM_ATTR.
  /// @param isrCallback function, or nullptr to remove.
  /// @param arg value passed to the function.
  void onFault(void (*isrCallback)(void *arg), void *arg = nullptr);

  // -- Low level

  /// Read one register.
  /// @return false on I2C error.
  bool readRegister(uint8_t reg, uint8_t &value);

  /// Write one register (also remembered for enable()).
  /// @return false on I2C error.
  bool writeRegister(uint8_t reg, uint8_t value);

  /// Read-modify-write a register.
  /// @param mask bits to change.
  /// @param value new values for those bits.
  /// @return false on I2C error.
  bool updateBits(uint8_t reg, uint8_t mask, uint8_t value);

  /// Internal: called from the interrupt handler.
  void isrEntry();

 private:
  TwoWire *w = nullptr;                 // I2C bus
  uint8_t addr = DEFAULT_ADDRESS;       // I2C address
  int en = -1, intr = -1;               // pins
  bool enabled = false;                 // EN state last set
  uint8_t shadow[7] = {};               // regs 0..6, valid where dirty is set
  uint8_t dirty = 0;                    // bit n: reg n written
  volatile bool faultFlag = false;      // set by the ISR
  volatile uint32_t faultIrqCount = 0;  // ISR calls
  bool irqOn = false;                   // interrupt attached
  void (*isrCb)(void *) = nullptr;      // user ISR callback
  void *isrArg = nullptr;               // its argument

  bool rawWrite(uint8_t reg, uint8_t value);  // no shadow copy
  bool modeBit(uint8_t bit, bool on);         // change one MODE bit
  bool outputIsOff();                         // OE read back as 0
  static void isrThunk(void *self);           // attachInterruptArg() target
};
