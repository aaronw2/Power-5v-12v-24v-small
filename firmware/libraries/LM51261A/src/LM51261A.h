/// @file LM51261A.h
/// @brief Arduino driver for the TI LM51261A-Q1 wide-input boost controller
/// with I2C.
///
/// Datasheet: TI LM51261A-Q1, sections 6.3.18, 6.5 and 7 (registers
/// 0x00-0x06).
///
/// I2C address 0x60..0x67, set by the CFG pin. 100/400 kHz, no clock
/// stretching. The interface only runs while UVLO/EN is above VEN-RISING and
/// is ready 1-2 ms after EN rises. Taking EN low reboots the device from its
/// OTP defaults, so settings are lost; enable() can write them back.
///
/// MIT licence.
#pragma once
#include <Arduino.h>
#include <Wire.h>

/// LM51261A driver. One object per device.
class LM51261A {
 public:
  static constexpr uint8_t DEFAULT_ADDRESS = 0x60;  ///< CFG level 1 or 9

  /// Register addresses.
  enum Reg : uint8_t {
    REG_VOUT = 0x00,             ///< output voltage / ATRK select
    REG_CONFIG1 = 0x01,          ///< OVP_MAX, NFAULT_TWARN, VOUT_SLEW
    REG_CONFIG2 = 0x02,          ///< OVP latch, mode, nFAULT, ICL, SS, UVLO
    REG_CONFIG3 = 0x03,          ///< TSDW, DEAD_TIME, SINGLE_DUAL
    REG_OPERATION_STATE = 0x04,  ///< state machine state (read only)
    REG_STATUS = 0x05,           ///< latched fault flags
    REG_CLEAR_FAULTS = 0x06,     ///< reading it clears REG_STATUS
  };

  /// Operating state (OPERATION_STATE register).
  enum State : uint8_t {
    STANDBY = 0,           ///< enabled, below UVLO, not switching
    START = 1,             ///< soft-start
    ACTIVE_DEM = 2,        ///< regulating in DEM (see Mode)
    ACTIVE_FPWM = 3,       ///< regulating in FPWM (see Mode)
    BYPASS = 4,            ///< VIN >= VOUT target: high side on, no switching
    HB_FAULT = 5,          ///< high-side driver supply fault
    VCC_FAULT = 6,         ///< VCC fault
    FAULT = 7,             ///< fault (e.g. OVP_MAX latched)
    THERMAL_SHUTDOWN = 8,  ///< over temperature
    VCC_CHECK = 9,         ///< checking VCC
    STATE_UNKNOWN = 0xFF,  ///< I2C read failed
  };

  /// STATUS_BYTE bits. Latched; clear with clearFaults() or clearStatus().
  enum StatusBit : uint8_t {
    ST_TSD_WARN = 1 << 0,  ///< close to thermal shutdown
    ST_TSD = 1 << 1,       ///< thermal shutdown
    ST_VOUT_UVP = 1 << 2,  ///< VOUT below the UV threshold
    ST_VOUT_OVP = 1 << 3,  ///< VOUT above the OV threshold
    ST_ILIM = 1 << 4,      ///< average input current limit
    ST_ICL = 1 << 5,       ///< peak current limit exceeded by 20 %
    ST_HB = 1 << 6,        ///< high-side driver UVLO
    ST_CML = 1 << 7,       ///< communication/logic/memory (CRC) error
  };

  /// OVP_MAX: absolute output overvoltage limit.
  enum OvpMax : uint8_t { OVP_64V = 0, OVP_50V, OVP_35V, OVP_28V5 };

  /// VOUT_SLEW: ramp rate when VOUT is changed over I2C (1 V steps).
  enum Slew : uint8_t {
    SLEW_OFF = 0,    ///< no ramp (DVS off)
    SLEW_1V_100US,   ///< 1 V per 100 us
    SLEW_1V_200US,   ///< 1 V per 200 us
    SLEW_1V_400US,   ///< 1 V per 400 us
    SLEW_1V_800US,   ///< 1 V per 800 us (reset default)
    SLEW_1V_1600US,  ///< 1 V per 1.6 ms
    SLEW_1V_3200US,  ///< 1 V per 3.2 ms
    SLEW_1V_6400US,  ///< 1 V per 6.4 ms
  };

  /// OPERATION_MODE: how the converter behaves at light load and whether
  /// inductor current may flow backwards (datasheet 6.3.6). The two modes
  /// behave the same at medium and heavy load, where the inductor current
  /// never reaches zero (continuous conduction). They differ once the load
  /// is small enough for the current ripple to reach zero:
  ///
  /// DEM - Diode Emulation Mode
  ///  - The high-side (synchronous) FET is switched off when its current
  ///    falls to zero (ZCD threshold VZCD ~3 mV across the sense resistor),
  ///    as a diode would. Current never flows from VOUT back to VIN.
  ///  - Light load: discontinuous conduction (DCM), then pulse skipping when
  ///    COMP falls below ~0.46 V (datasheet Eq. 5/6 give the skip-entry
  ///    current). The minimum peak inductor current is limited.
  ///  + Best light-load and standby efficiency: fewer switching cycles, no
  ///    circulating current.
  ///  + Cannot push energy back into the input supply.
  ///  + In DEM the minimum input voltage is not limited by the maximum duty
  ///    cycle (DMAX).
  ///  - Switching frequency and output ripple vary with load; skipping makes
  ///    low-frequency ripple (may be audible, harder to filter for EMI).
  ///  - Slower response to a load step from light load (has to leave skip).
  ///  - The output cannot be pulled down actively: after lowering VOUT
  ///    with setVoltage(), VOUT only falls as fast as the load discharges
  ///    the output capacitors.
  ///  - Soft start always runs in DEM, whatever this setting is.
  ///
  /// FPWM - Forced Pulse Width Modulation
  ///  - Switches at the fixed frequency at every load, always in continuous
  ///    conduction. At light load the inductor current goes negative for
  ///    part of each cycle (energy flows from VOUT back to VIN).
  ///  - Negative current is limited by the COMP minimum clamp (~-20 mV
  ///    across the sense resistor, ~0.16 V on COMP) with a hard negative
  ///    peak limit of ~-28 mV.
  ///  + Constant frequency: predictable ripple and EMI spectrum (works with
  ///    spread spectrum and SYNCIN), easy to filter.
  ///  + Fastest transient response at light load.
  ///  + Can actively lower VOUT: a downward setVoltage() ramp is followed
  ///    by returning output energy to the input.
  ///  - Lower efficiency at light load (switching losses every cycle plus
  ///    circulating current); higher no-load input current.
  ///  - Reverse current flows into the input supply. That supply (or any
  ///    load switch in front of it) must accept it.
  ///  - In continuous conduction the minimum input voltage is limited by
  ///    DMAX (datasheet Eq. 23).
  ///
  /// BYPASS (not selectable; entered automatically in either mode) turns the
  /// high-side FET on continuously when VOUT target < VIN - 100 mV and COMP
  /// is at its minimum. Reverse current is then blocked in DEM (exit at
  /// VZCD_BYP ~-2.5 mV) and limited in FPWM (exit at VNCLTH).
  ///
  /// The mode can be changed at any time, including while switching.
  /// OPERATION_STATE reports ACTIVE_DEM or ACTIVE_FPWM.
  ///
  /// Power-5v-12v-24v board: MODE is tied to VCC through R406 (5.1 kOhm), so
  /// MODE_PIN means FPWM. The 10 mOhm input sense resistor (R402) allows
  /// about 2 A of reverse current (2.8 A peak limit) into VBUS in FPWM.
  enum Mode : uint8_t {
    MODE_PIN = 0,   ///< MODE pin decides: < 0.4 V DEM, > 1.2 V FPWM (default)
    MODE_DEM = 1,   ///< diode emulation: efficient, no reverse current
    MODE_FPWM = 2,  ///< forced PWM: fixed frequency, reverse current allowed
  };

  /// TSDW: thermal warning margin below the shutdown temperature.
  enum TsdWarn : uint8_t { TSDW_20C = 0, TSDW_35C, TSDW_50C, TSDW_70C };

  /// DEAD_TIME: minimum gate-drive dead time.
  enum DeadTime : uint8_t {
    DT_14NS = 0,
    DT_30NS,
    DT_50NS,
    DT_75NS,
    DT_100NS,  ///< default
    DT_125NS,
    DT_150NS,
    DT_200NS,
  };

  /// Raw register values, from readAll().
  struct Registers {
    uint8_t vout;     ///< REG_VOUT
    uint8_t config1;  ///< REG_CONFIG1
    uint8_t config2;  ///< REG_CONFIG2
    uint8_t config3;  ///< REG_CONFIG3
    uint8_t state;    ///< REG_OPERATION_STATE
    uint8_t status;   ///< REG_STATUS
  };

  /// Start the driver. The EN pin keeps its current level.
  /// @param wire I2C bus, already started.
  /// @param address 7-bit address 0x60..0x67 (CFG pin).
  /// @param enPin GPIO driving UVLO/EN, or -1 if not controlled.
  /// @param nFaultPin GPIO wired to nFAULT (open drain, low = UV/OVP/fault
  ///   and low in shutdown), or -1.
  /// @return false if the device is enabled but does not answer.
  bool begin(TwoWire &wire = Wire, uint8_t address = DEFAULT_ADDRESS,
             int enPin = -1, int nFaultPin = -1);

  /// Detach the nFAULT interrupt.
  void end();

  /// @return true if the device acknowledges its address.
  bool isConnected();

  // -- Enable
  // -----------------------------------------------------------------------

  /// Drive UVLO/EN. When enabling, wait for the I2C interface and, if asked,
  /// write back every register set through this driver.
  /// @param on true = enable.
  /// @param readyMs how long to wait for the interface.
  /// @param restoreSettings rewrite the registers set earlier.
  /// @return false if there is no EN pin, or the device did not answer.
  bool enable(bool on, uint32_t readyMs = 5, bool restoreSettings = true);

  /// @return the EN state last set (true if no EN pin).
  bool isEnabled() const { return enabled; }

  // -- Output voltage
  // ---------------------------------------------------------------

  /// Program VOUT over I2C. The change ramps at the slew rate; 110 % OVP and
  /// UVP are off during the ramp.
  /// @param volts 6..60 V in 1 V steps.
  /// @return false if out of range or I2C error.
  bool setVoltage(uint8_t volts);

  /// Let the ATRK/DTRK pin set VOUT again (the reset default).
  bool useTrackingPin();

  /// @return the I2C VOUT setting in volts (6..60), 0 if the ATRK/DTRK pin
  ///   sets VOUT, -1 on I2C error.
  int voltageSetting();

  /// Set the VOUT ramp rate used by setVoltage().
  /// @param s Slew value.
  bool setSlewRate(Slew s);

  // -- Configuration
  // ----------------------------------------------------------------

  /// Set the absolute overvoltage limit.
  /// @param o 64, 50, 35 or 28.5 V.
  bool setOvpMax(OvpMax o);

  /// Behaviour at OVP_MAX.
  /// @param latch true = shut down and latch (EN toggle needed, default),
  ///   false = 1 V hysteresis.
  bool setOvpMaxLatch(bool latch);

  /// @param on pull nFAULT low on the thermal warning too.
  bool setNFaultOnTempWarning(bool on);

  /// @param on pull nFAULT low on overvoltage too (default: UV only).
  bool setNFaultOnOvp(bool on);

  /// Choose DEM or FPWM (CONFIG2 OPERATION_MODE), overriding the MODE pin.
  /// Takes effect at once, even while switching. See the Mode enum for how
  /// the two behave. In short: DEM for efficiency at light load and no
  /// reverse current into the input; FPWM for fixed-frequency, low-noise
  /// operation, the fastest transients and actively lowering VOUT.
  /// @param m MODE_PIN (follow the pin), MODE_DEM or MODE_FPWM.
  /// @return false on I2C error.
  bool setMode(Mode m);

  /// @param latch shut down when the peak current limit is exceeded by
  ///   20 % (default: keep running).
  bool setPeakLimitLatch(bool latch);

  /// @param on enable clock dithering (spread spectrum).
  bool setSpreadSpectrum(bool on);

  /// @param on start regardless of the UVLO pin level (UVLO bit).
  bool setUvloOverride(bool on);

  /// @param t thermal warning margin below shutdown.
  bool setTsdWarning(TsdWarn t);

  /// Gate-drive dead time. Locked once the device reaches START.
  /// @param d DeadTime value.
  bool setDeadTime(DeadTime d);

  /// Single/dual-chip and SYNCIN setting. Locked once the device reaches
  /// START.
  /// @param mode 0 = single, 1 = single with ext. clock, 2..7 = secondary.
  bool setSingleDual(uint8_t mode);

  // -- State and faults
  // -------------------------------------------------------------

  /// @return the operating state, STATE_UNKNOWN on I2C error.
  State state();

  /// @param s a State value.
  /// @return its name, e.g. "Active DEM".
  static const char *stateName(uint8_t s);

  /// @return true in ACTIVE_DEM, ACTIVE_FPWM or BYPASS.
  bool isSwitching();

  /// Wait until the device regulates (ACTIVE_DEM/FPWM or BYPASS).
  /// @param timeoutMs give-up time.
  /// @return true if regulating; false on a fault state or timeout.
  bool waitRegulating(uint32_t timeoutMs = 50);

  /// @return STATUS_BYTE (StatusBit flags), -1 on I2C error.
  int status();

  /// Clear every latched STATUS_BYTE flag (reads CLEAR_FAULTS).
  bool clearFaults();

  /// Clear single STATUS_BYTE flags.
  /// @param bits StatusBit flags to clear.
  bool clearStatus(uint8_t bits);

  /// @param status STATUS_BYTE value.
  /// @return the set flags as text, e.g. "VOUT OVP, TSD warning", or "ok".
  static String statusString(uint8_t status);

  /// Read registers 0x00-0x05 in one transfer.
  /// @param r filled in.
  /// @return false on I2C error.
  bool readAll(Registers &r);

  // -- nFAULT pin
  // ---------------------------------------------------------------------

  /// @return true if nFAULT is low (false if no pin was given).
  bool faultPinActive() const;

  /// Attach a falling-edge interrupt to nFAULT that sets a flag. nFAULT is
  /// also low while disabled, so attach it after enable().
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

  /// Set a function to run inside the nFAULT ISR. Keep it short: no I2C,
  /// no Serial. On ESP32 it must be IRAM_ATTR.
  /// @param isrCallback function, or nullptr to remove.
  /// @param arg value passed to the function.
  void onFault(void (*isrCallback)(void *arg), void *arg = nullptr);

  // -- Low level
  // --------------------------------------------------------------------

  /// Read one register.
  /// @param reg register address.
  /// @param value receives the value.
  /// @return false on I2C error.
  bool readRegister(uint8_t reg, uint8_t &value);

  /// Write one register (also remembered for enable()).
  /// @param reg register address.
  /// @param value new value.
  /// @return false on I2C error.
  bool writeRegister(uint8_t reg, uint8_t value);

  /// Read-modify-write a register.
  /// @param reg register address.
  /// @param mask bits to change.
  /// @param value new values for those bits.
  /// @return false on I2C error.
  bool updateBits(uint8_t reg, uint8_t mask, uint8_t value);

  /// Internal: called from the interrupt handler.
  void isrEntry();

 private:
  TwoWire *w = nullptr;                          // I2C bus
  uint8_t addr = DEFAULT_ADDRESS;                // I2C address
  int en = -1, nFault = -1;                      // pins
  bool enabled = false;                          // EN state last set
  uint8_t shadow[4] = {0x3F, 0x04, 0x80, 0xA1};  // regs 0..3, reset values
  uint8_t dirty = 0;                             // bit n: reg n written
  volatile bool faultFlag = false;               // set by the ISR
  volatile uint32_t faultIrqCount = 0;           // ISR calls
  bool irqOn = false;                            // interrupt attached
  void (*isrCb)(void *) = nullptr;               // user ISR callback
  void *isrArg = nullptr;                        // its argument
  static void isrThunk(void *self);              // attachInterruptArg() target
};
