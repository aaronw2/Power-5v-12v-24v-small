/// @file CYPD3177.h
/// @brief Arduino driver for the Infineon (Cypress) CYPD3177 EZ-PD BCR USB
/// Power Delivery sink controller.
///
/// The CYPD3177 negotiates a USB-PD contract on its own, using the voltage
/// and current set by resistors on its VBUS_MIN, VBUS_MAX, ISNK_COARSE and
/// ISNK_FINE pins. Over I2C (the Host Processor Interface, HPI, address 0x08)
/// a host can read the status, read the source's capabilities, replace the
/// sink capabilities to ask for another voltage/current, and receive events.
///
/// HPI model: 16-bit register addresses, sent LSB first; data little-endian.
/// Writing a command register queues a response in DEV_RESPONSE or
/// PD_RESPONSE and pulls HPI_INT low. The host reads the response (and any
/// data from the read data memory), then clears the bit in INTERRUPT.
/// Asynchronous events (attach, contract, source caps, ...) use the same
/// path.
///
/// Sources: "EZ-PD BCR-PLUS/BCR-LITE Host Processor Interface Specification"
/// (Infineon 002-33575 Rev *A), which describes the same HPI as the CYPD3177.
/// Registers that spec added are marked [BCR-PLUS]; a CYPD3177 may answer
/// them with RESP_INVALID_COMMAND or RESP_NOT_SUPPORTED. Every command
/// returns the chip's response code so the caller can tell.
/// PDO/RDO bit layouts: USB Power Delivery specification rev 3.1/3.2, 6.4.
///
/// Units: voltages in millivolts (mV), currents in milliamps (mA), power in
/// milliwatts (mW), times in milliseconds (ms) unless the name says
/// otherwise.
///
/// MIT licence.
#pragma once
#include <Arduino.h>
#include <Wire.h>

#if defined(ESP32)
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#endif
#ifndef IRAM_ATTR
#define IRAM_ATTR
#endif

namespace cypd {

// ---- HPI registers ----------------------------------------------------------

/// HPI register addresses. Size and access are given for each:
/// RO read-only, WO write-only (command), R/W1C write 1 to clear.
enum Reg : uint16_t {
  REG_DEVICE_MODE = 0x0000,       ///< 1 byte RO: firmware mode
  REG_SILICON_ID = 0x0002,        ///< 2 bytes RO
  REG_INTERRUPT = 0x0006,         ///< 1 byte R/W1C: bit0 device, bit1 PD port
  REG_RESET = 0x0008,             ///< 2 bytes WO: 'R', 0 = I2C / 1 = device
  REG_DEV_RESPONSE = 0x007E,      ///< 2 bytes RO: code, length
  REG_DM_CONTROL = 0x1000,        ///< 2 bytes WO: send PD data message (VDM)
  REG_SELECT_SINK_PDO = 0x1005,   ///< 1 byte WO: sink PDO mask / new list
  REG_PD_CONTROL = 0x1006,        ///< 1 byte WO: send PD control message
  REG_PD_STATUS = 0x1008,         ///< 4 bytes RO: contract / roles
  REG_TYPE_C_STATUS = 0x100C,     ///< 1 byte RO: attach, polarity, Rp
  REG_BUS_VOLTAGE = 0x100D,       ///< 1 byte RO: VBUS in 100 mV units
  REG_CURRENT_PDO = 0x1010,       ///< 4 bytes RO: source PDO in use
  REG_CURRENT_RDO = 0x1014,       ///< 4 bytes RO: request sent
  REG_EVENT_MASK = 0x1024,        ///< 4 bytes R/W: events that raise HPI_INT
  REG_EVENT_STATUS = 0x1034,      ///< 4 bytes R/W1C: sticky events [BCR-PLUS]
  REG_SINK_RDO_REQUEST = 0x1054,  ///< 4 bytes WO: raw request [BCR-PLUS]
  REG_BUS_CURRENT = 0x1058,       ///< 1 byte RO: 50 mA units, 5 mOhm [BCR-PLUS]
  REG_FAULT_PIN_MASK = 0x1080,    ///< 1 byte R/W [BCR-PLUS]
  REG_SNK_FET_DISABLE = 0x1084,   ///< 1 byte WO [BCR-PLUS]
  REG_SNK_FET_CONTROL = 0x1085,   ///< 1 byte WO [BCR-PLUS]
  REG_SAFE_PWR_CONTROL = 0x1086,  ///< 1 byte WO [BCR-PLUS]
  REG_OVP_CONFIG = 0x1088,        ///< 4 bytes R/W [BCR-PLUS]
  REG_OCP_CONFIG = 0x108C,        ///< 4 bytes R/W [BCR-PLUS]
  REG_OTP_CONFIG = 0x1090,        ///< 4 bytes R/W [BCR-PLUS]
  REG_CHARGING_MODE_DISABLE = 0x1094,  ///< 1 byte WO [BCR-PLUS]
  REG_CHARGING_MODE_STATUS = 0x1095,   ///< 1 byte RO [BCR-PLUS]
  REG_PD_RESPONSE = 0x1400,     ///< 4 bytes RO: code, len1, len2 (16-bit)
  REG_READ_DATA_MEM = 0x1404,   ///< 264 bytes RO: 0x1404..0x150B
  REG_WRITE_DATA_MEM = 0x1800,  ///< 512 bytes WO: 0x1800..0x19FF
};

// ---- Response and event codes -----------------------------------------------

/// Codes found in DEV_RESPONSE / PD_RESPONSE. Bit 7 set means an
/// asynchronous event; clear means the response to a command.
enum Response : uint8_t {
  RESP_NONE = 0x00,                ///< nothing queued / still busy
  RESP_SUCCESS = 0x02,             ///< command handled
  RESP_INVALID_COMMAND = 0x05,     ///< bad signature or command
  RESP_COMMAND_FAILED = 0x06,      ///< could not send now, retry later
  RESP_INVALID_ARGUMENT = 0x09,    ///< bad argument / reserved bits set
  RESP_NOT_SUPPORTED = 0x0A,       ///< not supported in this mode/part
  RESP_TRANSACTION_FAILED = 0x0C,  ///< PD message got no GoodCRC
  RESP_PD_COMMAND_FAILED = 0x0D,   ///< not attached / no contract / busy
  RESP_PORT_BUSY = 0x12,           ///< PD PHY busy
  // Device events (DEV_RESPONSE)
  EVT_RESET_COMPLETE = 0x80,  ///< reset done, chip running again
  EVT_QUEUE_OVERFLOW = 0x81,  ///< events were dropped
  EVT_OVERCURRENT = 0x82,     ///< VBUS overcurrent, sink FET off
  EVT_OVERVOLTAGE = 0x83,     ///< VBUS outside range, sink FET off
  // Port events (PD_RESPONSE)
  EVT_CONNECTED = 0x84,         ///< Type-C attach
  EVT_DISCONNECTED = 0x85,      ///< Type-C detach
  EVT_CONTRACT_DONE = 0x86,     ///< data: result byte, 3 reserved, RDO
  EVT_SWAP_DONE = 0x87,         ///< data role / VCONN swap finished
  EVT_PS_RDY = 0x8A,            ///< PS_RDY received
  EVT_GOTO_MIN = 0x8B,          ///< GotoMin received
  EVT_ACCEPT = 0x8C,            ///< Accept received
  EVT_REJECT = 0x8D,            ///< Reject received
  EVT_WAIT = 0x8E,              ///< Wait received
  EVT_HARD_RESET_RX = 0x8F,     ///< Hard_Reset received
  EVT_VDM_RX = 0x90,            ///< data: header(2), SOP, 0, VDM hdr, VDOs
  EVT_SOURCE_CAPS = 0x91,       ///< data: header(2), SOP, 0, source PDOs
  EVT_SINK_CAPS = 0x92,         ///< data: header(2), SOP, 0, sink PDOs
  EVT_HARD_RESET_TX = 0x9A,     ///< Hard_Reset sent
  EVT_SOFT_RESET_TX = 0x9B,     ///< Soft_Reset sent
  EVT_SOURCE_DISABLED = 0x9D,   ///< no PD: Type-C-only or legacy charger
  EVT_NO_VDM_RESPONSE = 0x9F,   ///< partner did not answer a VDM
  EVT_ERROR_RECOVERY = 0xA1,    ///< Type-C error recovery
  EVT_BATTERY_STATUS = 0xA2,    ///< Battery_Status received
  EVT_ALERT = 0xA3,             ///< Alert received
  EVT_NOT_SUPPORTED_RX = 0xA4,  ///< Not_Supported received
  EVT_RP_CHANGE = 0xAA,         ///< source changed its Rp (current level)
  EVT_EXT_MESSAGE = 0xAC,       ///< PD 3.0 extended message received
  EVT_CC_OVP = 0xBA,            ///< overvoltage on CC (shorted to VBUS?)
  // Returned by this library, never by the chip
  RESP_I2C_ERROR = 0xFE,  ///< I2C transfer failed
  RESP_TIMEOUT = 0xFF,    ///< no response within the timeout
};

/// EVENT_MASK bits: which asynchronous events are reported (and raise
/// HPI_INT). All bits are 0 after a reset.
enum EventMask : uint32_t {
  EM_OVERCURRENT = 1ul << 1,   ///< EVT_OVERCURRENT
  EM_OVERVOLTAGE = 1ul << 2,   ///< EVT_OVERVOLTAGE
  EM_CONNECT = 1ul << 3,       ///< EVT_CONNECTED
  EM_DISCONNECT = 1ul << 4,    ///< EVT_DISCONNECTED
  EM_CONTRACT = 1ul << 5,      ///< EVT_CONTRACT_DONE
  EM_CTRL_MSG = 1ul << 6,      ///< PS_RDY, Accept, Reject, Wait, HR, DR swap
  EM_VDM = 1ul << 7,           ///< EVT_VDM_RX
  EM_SOURCE_CAPS = 1ul << 8,   ///< EVT_SOURCE_CAPS
  EM_SINK_CAPS = 1ul << 9,     ///< EVT_SINK_CAPS
  EM_ERRORS = 1ul << 11,       ///< resets sent, source disabled, timeouts
  EM_RP_CHANGE = 1ul << 13,    ///< EVT_RP_CHANGE
  EM_OVERTEMP = 1ul << 16,     ///< overtemperature
  EM_EXT_MESSAGE = 1ul << 17,  ///< EVT_EXT_MESSAGE
  EM_ALL = 0x00032BFEul,       ///< every event above
};

/// PD_CONTROL commands (control messages sent to the source).
enum PdControl : uint8_t {
  PDC_GET_SOURCE_CAP = 0x0A,      ///< re-negotiates: VBUS may drop briefly
  PDC_HARD_RESET = 0x0D,          ///< VBUS goes to 0 V, then 5 V
  PDC_SOFT_RESET = 0x0E,          ///< may re-negotiate
  PDC_GET_SOURCE_CAP_EXT = 0x16,  ///< extended source capabilities
  PDC_GET_STATUS = 0x17,          ///< source status
  PDC_NOT_SUPPORTED = 0x18,       ///< reply Not_Supported
};

// ---- Power Data Objects -----------------------------------------------------

/// Kind of Power Data Object.
enum PdoType : uint8_t {
  PDO_FIXED,     ///< fixed voltage
  PDO_VARIABLE,  ///< voltage range, current limit
  PDO_BATTERY,   ///< voltage range, power limit
  PDO_PPS,       ///< SPR programmable power supply (20 mV steps)
  PDO_EPR_AVS,   ///< EPR adjustable voltage supply (power limit)
  PDO_SPR_AVS,   ///< SPR adjustable voltage supply (PD 3.2)
  PDO_UNKNOWN    ///< reserved encoding
};

/// A decoded Power Data Object (source or sink capability).
struct Pdo {
  uint32_t raw = 0;            ///< the 32-bit object as received
  PdoType type = PDO_UNKNOWN;  ///< kind of supply
  uint32_t minMv = 0;          ///< lowest voltage (fixed: = maxMv)
  uint32_t maxMv = 0;          ///< highest voltage
  uint32_t maxMa = 0;          ///< current limit (0 for battery/EPR AVS)
  uint32_t maxMw = 0;          ///< power limit (others: maxMv * maxMa)
  // Fixed-supply flags; sources set them in PDO #1 only.
  bool dualRolePower = false;    ///< can also be a sink
  bool usbSuspend = false;       ///< source: USB suspend supported
  bool unconstrained = false;    ///< mains powered / unconstrained
  bool usbComm = false;          ///< USB data capable
  bool dualRoleData = false;     ///< can swap data role
  bool unchunkedExt = false;     ///< unchunked extended messages
  bool eprCapable = false;       ///< EPR mode capable
  bool ppsPowerLimited = false;  ///< PPS: current limited by PDP

  /// Decode a raw PDO.
  /// @param raw 32-bit PDO as sent on the wire (little-endian decoded).
  /// @return the decoded object; type PDO_UNKNOWN for reserved encodings.
  static Pdo decode(uint32_t raw);

  /// Human-readable summary, e.g. "Fixed 9.00 V 3.00 A (27.0 W)".
  String toString() const;

  /// Check whether a voltage lies inside this PDO's range.
  /// @param mv voltage in mV.
  /// @return true if minMv <= mv <= maxMv.
  bool covers(uint32_t mv) const { return mv >= minMv && mv <= maxMv; }
};

/// Build a fixed-supply sink PDO.
/// @param mv voltage, 50 mV steps (rounded down).
/// @param ma operating current, 10 mA steps (rounded down).
/// @param higherCapability sink would like more than vSafe5V (PDO #1 only).
/// @param unconstrained sink has unconstrained power (PDO #1 only).
/// @param usbComm sink can do USB data (PDO #1 only).
/// @return the 32-bit PDO.
uint32_t makeFixedPdo(uint32_t mv, uint32_t ma, bool higherCapability = false,
                      bool unconstrained = false, bool usbComm = false);

/// Build a variable-supply sink PDO.
/// @param minMv lowest acceptable voltage (50 mV steps).
/// @param maxMv highest acceptable voltage (50 mV steps).
/// @param ma operating current (10 mA steps).
uint32_t makeVariablePdo(uint32_t minMv, uint32_t maxMv, uint32_t ma);

/// Build a battery sink PDO.
/// @param minMv lowest acceptable voltage (50 mV steps).
/// @param maxMv highest acceptable voltage (50 mV steps).
/// @param mw operating power (250 mW steps).
uint32_t makeBatteryPdo(uint32_t minMv, uint32_t maxMv, uint32_t mw);

/// Build a PPS sink APDO.
/// @param minMv lowest voltage (100 mV steps).
/// @param maxMv highest voltage (100 mV steps).
/// @param ma maximum current (50 mA steps).
uint32_t makePpsPdo(uint32_t minMv, uint32_t maxMv, uint32_t ma);

/// Build a Request Data Object for a fixed or variable source PDO.
/// @param position 1-based index of the source PDO being requested.
/// @param opMa operating current (10 mA steps).
/// @param maxMa maximum operating current (10 mA steps).
/// @param mismatch set when the source cannot meet the sink's needs.
/// @param usbComm sink does USB data.
/// @param noUsbSuspend sink does not want USB suspend.
uint32_t makeFixedRdo(uint8_t position, uint32_t opMa, uint32_t maxMa,
                      bool mismatch = false, bool usbComm = false,
                      bool noUsbSuspend = true);

/// Build a Request Data Object for a PPS source APDO.
/// @param position 1-based index of the PPS APDO.
/// @param mv output voltage (20 mV steps).
/// @param ma operating current (50 mA steps).
/// @param mismatch, usbComm, noUsbSuspend as for makeFixedRdo().
uint32_t makePpsRdo(uint8_t position, uint32_t mv, uint32_t ma,
                    bool mismatch = false, bool usbComm = false,
                    bool noUsbSuspend = true);

/// A decoded Request Data Object.
struct Rdo {
  uint32_t raw = 0;           ///< the 32-bit object
  uint8_t position = 0;       ///< 1-based source PDO index requested
  bool giveBack = false;      ///< GiveBack flag
  bool mismatch = false;      ///< capability mismatch flag
  bool usbComm = false;       ///< USB communications capable
  bool noUsbSuspend = false;  ///< no USB suspend
  uint32_t opMa = 0;          ///< operating current (battery: mW)
  uint32_t maxMa = 0;         ///< max operating current (battery: mW)
  uint32_t ppsMv = 0;         ///< PPS output voltage (PPS only)

  /// Decode a raw RDO. The layout depends on the PDO it refers to.
  /// @param raw 32-bit RDO.
  /// @param forType type of the source PDO at raw's position.
  static Rdo decode(uint32_t raw, PdoType forType = PDO_FIXED);
};

// ---- Status snapshots -------------------------------------------------------

/// TYPE_C_STATUS decoded.
struct TypeCStatus {
  uint8_t raw = 0;           ///< register value
  bool connected = false;    ///< a partner is attached
  bool cc2 = false;          ///< plug polarity: true = CC2
  uint8_t attached = 0;      ///< 0 nothing, 2 source, 3 debug accessory
  uint16_t rpCurrentMa = 0;  ///< source Rp: 900 (USB default), 1500, 3000
};

/// PD_STATUS decoded.
struct PdStatus {
  uint32_t raw = 0;               ///< register value
  bool dfp = false;               ///< data role is DFP
  bool contract = false;          ///< explicit PD contract exists
  bool sinkTxNG = false;          ///< Rp = SinkTxNG: don't start messages
  bool peReady = false;           ///< policy engine in PE_SNK_Ready
  uint8_t ourRev = 0;             ///< our PD revision: 0 = 2.0, 1 = 3.0
  bool partnerPd3 = false;        ///< partner speaks PD 3.0
  bool partnerUnchunked = false;  ///< partner supports unchunked messages
};

/// Everything about the active power contract, from contract().
struct Contract {
  bool attached = false;     ///< a source is attached
  bool pd = false;           ///< explicit PD contract (else Type-C only)
  uint32_t vbusMv = 0;       ///< measured VBUS (BUS_VOLTAGE)
  uint32_t mv = 0;           ///< negotiated voltage
  uint32_t ma = 0;           ///< negotiated operating current
  Pdo pdo;                   ///< source PDO the contract uses
  Rdo rdo;                   ///< request that made the contract
  uint16_t rpCurrentMa = 0;  ///< Type-C current when there is no PD
};

/// A response or event read from DEV_RESPONSE / PD_RESPONSE.
struct Event {
  uint8_t code = RESP_NONE;  ///< Response code (EVT_* if async)
  bool async = false;        ///< bit 7: asynchronous event
  bool device = false;       ///< from DEV_RESPONSE (else PD_RESPONSE)
  uint16_t length = 0;       ///< valid bytes in data[]
  uint8_t data[64];          ///< start of the read data memory
};

/// Name of a response or event code.
/// @param code a Response value.
/// @return a constant string such as "success" or "Type-C attach".
const char *responseName(uint8_t code);

// ---- Driver -----------------------------------------------------------------

/// CYPD3177 driver. One object per chip.
///
/// Thread safety: on ESP32 every public call takes an internal recursive
/// mutex. On other cores use the object from one context only.
class CYPD3177 {
 public:
  static constexpr uint8_t DEFAULT_ADDRESS = 0x08;  ///< fixed I2C address
  static constexpr uint8_t MAX_PDOS = 7;            ///< PD limit per message

  /// Start the driver. Clears any queued events and sets a default event
  /// mask (attach, detach, contract, source caps, OVP/OCP, errors, control
  /// messages).
  /// @param wire I2C bus, already started with Wire.begin().
  /// @param address 7-bit I2C address (0x08).
  /// @param intPin GPIO wired to HPI_INT (active low, open drain), or -1 to
  ///   read the INTERRUPT register over I2C instead.
  /// @param useInterrupt attach a falling-edge interrupt to intPin.
  /// @return true if the chip answered.
  bool begin(TwoWire &wire = Wire, uint8_t address = DEFAULT_ADDRESS,
             int intPin = -1, bool useInterrupt = true);

  /// Detach the interrupt and stop the event task (ESP32).
  void end();

  /// @return true if the chip acknowledges on I2C.
  bool isConnected();

  // -- Identification and status ---------------------------------------------

  /// @return DEVICE_MODE (CYPD3177 application firmware reads 0x95,
  ///   BCR-PLUS 0x81), or 0 on error.
  uint8_t deviceMode();

  /// @return SILICON_ID, or 0 on error.
  uint16_t siliconId();

  /// Read the Type-C port status.
  /// @param s filled with the decoded register.
  /// @return false on I2C error.
  bool typeCStatus(TypeCStatus &s);

  /// Read the PD status.
  /// @param s filled with the decoded register.
  /// @return false on I2C error.
  bool pdStatus(PdStatus &s);

  /// @return VBUS measured by the chip in mV (100 mV resolution), 0 on error.
  uint32_t busVoltageMv();

  /// @return VBUS current in mA (50 mA resolution) [BCR-PLUS, needs a
  ///   5 mOhm sense resistor], 0 on error.
  uint32_t busCurrentMa();

  /// Read the source PDO the current contract uses.
  /// @param p filled with the decoded PDO.
  /// @return false on I2C error.
  bool currentPdo(Pdo &p);

  /// Read the request (RDO) that made the current contract.
  /// @param rdo raw 32-bit RDO.
  /// @return false on I2C error.
  bool currentRdo(uint32_t &rdo);

  /// Read everything about the contract in one call: attach state, VBUS,
  /// PDO, RDO and the resulting voltage/current.
  /// @param c filled in; with no PD contract mv = 5000 and ma = Rp current.
  /// @return false on I2C error.
  bool contract(Contract &c);

  /// Read the sticky EVENT_STATUS bits [BCR-PLUS].
  /// @param bits bit 0 attach, 1 detach, 2 contract, ... 31 overcurrent.
  /// @return false on I2C error.
  bool eventStatus(uint32_t &bits);

  /// Clear EVENT_STATUS bits [BCR-PLUS].
  /// @param bits 1 = clear that bit.
  /// @return false on I2C error.
  bool clearEventStatus(uint32_t bits);

  /// @return active legacy charging mode [BCR-PLUS]: 0 none, 1 BC1.2,
  ///   2 QC2.0, 4 AFC, 5 Apple.
  uint8_t chargingModeStatus();

  // -- Source capabilities
  // -----------------------------------------------------

  /// Get the source's capabilities (its PDO list).
  /// With request = true this sends Get_Source_Cap and waits for the
  /// Source_Capabilities event. The CYPD3177 then re-negotiates, so VBUS
  /// after the sink FET may drop briefly: keep the MCU powered from
  /// something else. With request = false it returns the list last seen
  /// (e.g. at attach, when EM_SOURCE_CAPS is enabled).
  /// @param out array that receives up to max PDOs.
  /// @param max size of out.
  /// @param request send Get_Source_Cap first.
  /// @param timeoutMs how long to wait for the capabilities.
  /// @return number of PDOs stored (0 on failure; see lastResponse()).
  int sourceCapabilities(Pdo *out, int max, bool request = true,
                         uint32_t timeoutMs = 2000);

  /// Copy the last received source capabilities without any bus traffic.
  /// @param out array that receives up to max PDOs.
  /// @param max size of out.
  /// @return number of PDOs stored (0 if none received yet).
  int cachedSourceCapabilities(Pdo *out, int max) const;

  /// @return highest voltage in the cached capabilities (mV), 0 if none.
  uint32_t maxSourceVoltageMv() const;

  /// Highest current the cached capabilities offer.
  /// @param atMv only PDOs that cover this voltage (0 = any PDO). For
  ///   battery/EPR AVS PDOs the current is power / voltage.
  /// @return current in mA, 0 if none.
  uint32_t maxSourceCurrentMa(uint32_t atMv = 0) const;

  /// @return highest power in the cached capabilities (mW), 0 if none.
  uint32_t maxSourcePowerMw() const;

  // -- Sink capability control (what the CYPD3177 asks for) -----------------

  /// Ask for a fixed voltage and current. Replaces the sink PDO list with
  /// [5 V 0.9 A, mv/ma] (the PD spec requires sink PDO #1 to be 5 V); for
  /// 5 V a single PDO is used. The chip re-negotiates: VBUS may drop
  /// briefly. Use waitContract() for the outcome.
  /// @param mv wanted voltage (50 mV steps).
  /// @param ma wanted operating current (10 mA steps).
  /// @return RESP_SUCCESS if the new list was accepted.
  uint8_t requestFixed(uint32_t mv, uint32_t ma);

  /// Accept any voltage in a range (variable sink PDO) at a current.
  /// @param minMv lowest acceptable voltage.
  /// @param maxMv highest acceptable voltage.
  /// @param ma operating current.
  /// @return RESP_SUCCESS if the new list was accepted.
  uint8_t requestRange(uint32_t minMv, uint32_t maxMv, uint32_t ma);

  /// Pick the highest fixed voltage the source offers that is <= maxMv and
  /// gives at least minMa, and request it at the source's full current.
  /// Fetches the source capabilities first if none are cached.
  /// @param maxMv highest voltage allowed.
  /// @param minMa lowest current needed.
  /// @param gotMv if not null, receives the chosen voltage.
  /// @return RESP_SUCCESS, or RESP_INVALID_ARGUMENT if no PDO fits.
  uint8_t requestBest(uint32_t maxMv, uint32_t minMa,
                      uint32_t *gotMv = nullptr);

  /// Replace the sink PDO list. Writes "SNKP" + PDOs to the write data
  /// memory, then SELECT_SINK_PDO. The chip re-negotiates.
  /// @param pdos 1..7 sink PDOs (makeFixedPdo() etc.); PDO #1 must be 5 V.
  /// @param count number of PDOs.
  /// @param mask PDOs to enable, bit 0 = PDO #1; 0 = all of them.
  /// @param unconstrained set the Unconstrained Power bit in PDO #1.
  /// @return the chip's response code.
  uint8_t setSinkPdos(const uint32_t *pdos, uint8_t count, uint8_t mask = 0,
                      bool unconstrained = false);

  /// Enable or disable PDOs of the current sink list without replacing it.
  /// @param mask bit 0 = PDO #1 ... bit 6 = PDO #7; 0 = resistor defaults.
  /// @param unconstrained set the Unconstrained Power bit in PDO #1.
  /// @return the chip's response code.
  uint8_t setSinkPdoMask(uint8_t mask, bool unconstrained = false);

  /// Go back to the sink PDOs set by the VBUS_MIN/VBUS_MAX/ISNK resistors
  /// (the same as after power-up).
  /// @return the chip's response code.
  uint8_t restoreDefaultSinkPdos();

  /// Send a raw Request Data Object [BCR-PLUS]. Needs a non-zero sink PDO
  /// mask (call setSinkPdos() or requestFixed() first). The chip does not
  /// check the RDO; a bad one can make the source reset.
  /// @param rdo from makeFixedRdo() / makePpsRdo().
  /// @return RESP_SUCCESS if the request was queued.
  uint8_t sendRequest(uint32_t rdo);

  /// Request a PPS voltage [BCR-PLUS]. Uses the cached capabilities to find
  /// a PPS APDO covering mv with at least ma, advertises a matching PPS sink
  /// PDO, waits for that contract, then sends the PPS request. The chip
  /// repeats the request every ~9 s as PPS requires.
  /// @param mv output voltage (20 mV steps).
  /// @param ma operating current (50 mA steps).
  /// @return RESP_SUCCESS, or RESP_INVALID_ARGUMENT if no PPS APDO fits.
  uint8_t requestPps(uint32_t mv, uint32_t ma);

  /// Wait for the PD contract event after a request.
  /// @param c filled with the contract afterwards (either way).
  /// @param timeoutMs how long to wait.
  /// @return true if a contract event arrived and reported success.
  bool waitContract(Contract &c, uint32_t timeoutMs = 3000);

  // -- PD messages
  // --------------------------------------------------------------

  /// Send a PD control message.
  /// @param cmd one of PdControl.
  /// @param timeoutMs wait for the response this long.
  /// @return the chip's response code (RESP_SUCCESS = GoodCRC received).
  uint8_t pdControl(PdControl cmd, uint32_t timeoutMs = 500);

  /// Send Hard_Reset: VBUS goes to 0 V, then 5 V, then re-negotiates.
  uint8_t hardReset() { return pdControl(PDC_HARD_RESET); }

  /// Send Soft_Reset.
  uint8_t softReset() { return pdControl(PDC_SOFT_RESET); }

  /// Send a PD data message, e.g. a VDM (include its VDM header).
  /// @param objects 32-bit data objects (no message header).
  /// @param count number of objects, 0..7.
  /// @param sop 0 = SOP (partner), 1 = SOP', 2 = SOP''.
  /// @param pd3 PD 3.0 data message (Alert, Battery_Status).
  /// @param extended extended data message.
  /// @return the chip's response code.
  uint8_t sendDataMessage(const uint32_t *objects, uint8_t count,
                          uint8_t sop = 0, bool pd3 = false,
                          bool extended = false);

  // -- Protection, FETs and pins [BCR-PLUS] ----------------------------------

  /// Choose which conditions drive the FAULT pin.
  /// @param mask bit0 mismatch, bit1 OVP, bit2 OCP, bit3 OTP.
  uint8_t setFaultPinMask(uint8_t mask);

  /// Configure VBUS overvoltage protection.
  /// @param enable true = enable with these settings ('C'), false = off.
  /// @param thresholdPct above the contract voltage, max 40 %.
  /// @param debounceUs delay before the port is disabled.
  uint8_t setOvp(bool enable, uint8_t thresholdPct = 20,
                 uint8_t debounceUs = 0);

  /// Configure VBUS overcurrent protection.
  /// @param enable true = enable with these settings, false = off.
  /// @param thresholdPct above the contract current, max 40 %.
  /// @param debounceMs delay before the fault.
  /// @param retries retries before the port is disabled.
  uint8_t setOcp(bool enable, uint8_t thresholdPct = 20, uint8_t debounceMs = 0,
                 uint8_t retries = 0);

  /// Configure overtemperature protection.
  /// @param enable true = enable with these settings, false = off.
  /// @param thresholdC trip temperature, max 100 C.
  /// @param debounceMs delay before error recovery.
  uint8_t setOtp(bool enable, uint8_t thresholdC = 90, uint8_t debounceMs = 0);

  /// Force the sink FET (consumer path) on or off.
  /// @param enable true = 'E' (on), false = 'D' (off).
  uint8_t setSinkFet(bool enable);

  /// Open the sink FET during re-negotiation when the new current is
  /// <= 500 mA.
  /// @param disable true = 'D' (do so), false = 'R' (default behaviour).
  uint8_t sinkFetDisableOnLowCurrent(bool disable);

  /// Enable or disable the SAFE_PWR_EN pin behaviour.
  /// @param enable true = 'E', false = 'D'.
  uint8_t setSafePower(bool enable);

  /// Turn off legacy charging (BC1.2, QC, AFC, Apple) detection.
  uint8_t disableLegacyCharging();

  // -- Events
  // -------------------------------------------------------------------

  /// Choose which asynchronous events are reported.
  /// @param mask EventMask bits.
  /// @return the chip's response code.
  uint8_t setEventMask(uint32_t mask);

  /// @return the event mask last set.
  uint32_t eventMask() const { return evMask; }

  /// Read and clear every queued response/event and call the onEvent()
  /// handler for each. Call it often (loop()) or use startEventTask(). With
  /// the interrupt attached it returns at once when nothing is pending.
  void poll();

  /// Set the function called for every response/event read by poll() or
  /// while a command waits. Runs in the caller's (or the event task's)
  /// context, not in the ISR.
  /// @param handler function taking the Event; nullptr to remove.
  void onEvent(void (*handler)(const Event &)) { userHandler = handler; }

  /// @return the last EVT_CONTRACT_DONE event (result byte and RDO).
  const Event &lastContractEvent() const { return contractEvt; }

  // -- Interrupt (HPI_INT pin)
  // ------------------------------------------------- The chip holds HPI_INT
  // low while anything is queued and re-asserts it 50 us after each clear. The
  // ISR only sets a flag: I2C is not allowed in an ISR, so poll() (or the event
  // task) does the reading.

  /// Attach a falling-edge interrupt to the intPin given to begin().
  /// @return false if there is no pin or it cannot interrupt.
  bool enableInterrupt();

  /// Detach the interrupt; poll() then checks the pin level instead.
  void disableInterrupt();

  /// @return true if the interrupt is attached.
  bool interruptEnabled() const { return irqOn; }

  /// @return true if the ISR fired or HPI_INT is still low (poll() has
  ///   work to do).
  bool interruptPending() const;

  /// @return number of interrupts since begin().
  uint32_t interruptCount() const { return irqCount; }

  /// Set a function to run inside the ISR, e.g. to wake a task. Keep it
  /// short: no I2C, no Serial. On ESP32 it must be IRAM_ATTR.
  /// @param isrCallback function, or nullptr to remove.
  /// @param arg value passed to the function.
  void onInterrupt(void (*isrCallback)(void *arg), void *arg = nullptr);

#if defined(ESP32)
  /// Wake a FreeRTOS task from the ISR (xTaskNotifyGive).
  /// @param task task handle, or nullptr to stop.
  void notifyTaskOnInterrupt(TaskHandle_t task) { notifyTask = task; }

  /// Start a background task that sleeps until the interrupt fires (or
  /// every pollMs with no interrupt pin) and then calls poll(). onEvent()
  /// handlers run in that task.
  /// @param pollMs polling period when there is no interrupt.
  /// @param priority FreeRTOS priority.
  /// @param stackBytes task stack size.
  /// @param core core to pin to, or tskNO_AFFINITY.
  /// @return false if the task could not be created.
  bool startEventTask(uint32_t pollMs = 50, UBaseType_t priority = 2,
                      uint32_t stackBytes = 4096, int core = tskNO_AFFINITY);

  /// Stop the background task (waits until it is not using the bus).
  void stopEventTask();
#endif

  // -- Reset
  // ----------------------------------------------------------------------

  /// Reset the chip's I2C block; queued commands and responses are flushed.
  /// @return the chip's response code.
  uint8_t resetI2C();

  /// Full chip reset: the sink FET opens (power is lost if nothing else
  /// supplies the system) and the contract is re-negotiated. The event
  /// mask is restored afterwards.
  /// @return EVT_RESET_COMPLETE, RESP_TIMEOUT or RESP_I2C_ERROR.
  uint8_t resetDevice();

  // -- Low level
  // ------------------------------------------------------------------

  /// Read consecutive registers / data memory.
  /// @param reg 16-bit HPI address.
  /// @param buf destination.
  /// @param len bytes to read.
  /// @return false on I2C error.
  bool readReg(uint16_t reg, void *buf, size_t len);

  /// Write consecutive registers / data memory. Command registers must be
  /// written whole in one call (they are at most 4 bytes).
  /// @param reg 16-bit HPI address.
  /// @param buf data.
  /// @param len bytes to write.
  /// @return false on I2C error.
  bool writeReg(uint16_t reg, const void *buf, size_t len);

  /// Write a command register and wait for its response. Events that arrive
  /// meanwhile are handled (onEvent()) as usual.
  /// @param reg command register.
  /// @param buf command data.
  /// @param len data length.
  /// @param portCommand true if the response comes in PD_RESPONSE.
  /// @param timeoutMs how long to wait.
  /// @return the response code, RESP_TIMEOUT or RESP_I2C_ERROR.
  uint8_t command(uint16_t reg, const void *buf, size_t len, bool portCommand,
                  uint32_t timeoutMs = 500);

  /// @return the last command response code.
  uint8_t lastResponse() const { return lastResp; }

  /// Internal: called from the interrupt handler.
  void isrEntry();

 private:
  TwoWire *w = nullptr;            // I2C bus
  uint8_t addr = DEFAULT_ADDRESS;  // I2C address
  int intPin = -1;                 // HPI_INT GPIO, -1 = none
  uint32_t evMask = 0;             // EVENT_MASK last written
  uint8_t lastResp = RESP_NONE;    // last command response
  void (*userHandler)(const Event &) = nullptr;
  volatile bool irqFlag = false;     // set by the ISR
  volatile uint32_t irqCount = 0;    // ISR calls
  bool irqOn = false;                // interrupt attached
  void (*isrCb)(void *) = nullptr;   // user ISR callback
  void *isrArg = nullptr;            // its argument
  static void isrThunk(void *self);  // attachInterruptArg() target
#if defined(ESP32)
  TaskHandle_t notifyTask = nullptr;  // task woken by the ISR
  TaskHandle_t eventTask = nullptr;   // startEventTask() task
  uint32_t eventPollMs = 50;          // its poll period without IRQ
  SemaphoreHandle_t mtx = nullptr;    // serialises bus access
  static void eventTaskFn(void *self);
#endif
  friend struct Lock;
  uint32_t srcPdos[MAX_PDOS] = {0};  // last source capabilities
  uint8_t srcCount = 0;              // number of them
  uint32_t srcCapsMillis = 0;        // when received (changes each time)
  bool contractSeen = false;         // contract event since last request
  Event contractEvt;                 // that event

  // Check INTERRUPT for queued responses; intr gets bit0/bit1.
  bool pending(uint8_t &intr);
  // Read one response/event (header + data) and clear its interrupt bit.
  bool readEvent(bool device, Event &e);
  // Update the caches from an event and call the user handler.
  void handle(const Event &e);
  // Wait for a command response or a given async event.
  bool waitFor(bool device, bool wantAsync, uint8_t wantCode, Event *out,
               uint32_t timeoutMs);
  // One-byte signature command ('E', 'D', ...) to a port register.
  uint8_t signatureCommand(uint16_t reg, uint8_t sig);
};

}  // namespace cypd

using cypd::CYPD3177;
