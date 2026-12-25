// PowerBoardTest - user settings
#pragma once

#define FW_NAME "PowerBoardTest"
#define FW_VERSION "1.4.0-small"

// ---- Network ----------------------------------------------------------------
// Wi-Fi credentials can be left empty here and set at run time from the serial
// console:  wifi <ssid> <password>   (saved in flash, survives OTA updates).
// If no network is configured, or it cannot be joined within WIFI_CONNECT_MS,
// the board starts its own access point "PowerBoard-XXXX" (password
// AP_PASSWORD).
#define WIFI_SSID ""
#define WIFI_PASSWORD ""
#define WIFI_CONNECT_MS 15000
#define HOSTNAME "power-board"     // http://power-board.local/
#define AP_PASSWORD "powerboard"   // min. 8 characters
#define OTA_USER "admin"           // web /update login
#define OTA_PASSWORD "powerboard"  // web /update and Arduino IDE network upload

// ---- 12V converter and current monitor --------------------------------------
#define RAIL_12V_MV 12000       // 12V rail setting at power-up
#define RAIL_12V_MIN_MV 6000    // U501 can shut off below 4.35 V
#define RAIL_12V_MAX_MV 12000   // the fans on this rail are 12 V parts
#define RAIL_12V_LIMIT_MA 2000  // current limit of the TPS55289 itself
#define R313_MOHM 24           // 12V current sense resistor
#define R609_MOHM 13            // 5V current sense resistor
// INA3221 limits. Critical = one 1.1 ms reading, warning = average of a few.
// Both are below the converters' own limits: 2.0 A (12V) and 3.85 A (5V).
#define RAIL_12V_CRIT_MA 1900
#define RAIL_12V_WARN_MA 1700
#define RAIL_5V_CRIT_MA 3600
#define RAIL_5V_WARN_MA 3300
// 36V converter input from VBUS (INA3221 channel 3, across R402). The
// LM51261A limits its average input to about 3.0 A itself (R405).
#define R402_MOHM 10
#define RAIL_36V_IN_CRIT_MA 4000
#define RAIL_36V_IN_WARN_MA 2500
#define RAIL_36V_IDLE_MA 300  // test: most input current with the converter unloaded
// The DRV81646s run their logic from VM: U501 from +12V (VM1), and U502 is
// reached through it. No SPI clock until +12V measures this (UVLO 4.45 V max).
#define DRV_VM_MIN_MV 5000

// ---- Test limits ------------------------------------------------------------
#define RAIL_5V_ON_MS 500    // max time for PG_5V to go high
#define RAIL_12V_ON_MS 1000  // max time for 12V to be in range, PG_12 high
#define RAIL_36V_ON_MS \
  3000                    // max time for nFAULT (PG_36) to go high (soft start)
#define RAIL_OFF_MS 500   // time allowed for PG to drop after disable
#define RAIL_TOLERANCE_PCT 5  // measured 5V and 12V against their setting
#define VBUS_MIN_MV 4500  // CYPD3177 BUS_VOLTAGE must be at least this
#define TEMP_MIN_C 5.0f   // TMP102 plausible board temperature
#define TEMP_MAX_C 60.0f
#define MOTOR_PULSE_MS 500       // time each DRV81646 output is switched on
#define J204_STEP_MS 300         // walking-1 step on the 5V outputs
#define BUTTON_TIMEOUT_MS 20000  // time allowed to press each button
#define BUTTON_DEBOUNCE_MS 30

// J205 buttons: 1 = button connects the pin to GND (pin 6), internal pull-up
// used.
//               0 = button connects the pin to +3V3 (pin 1), internal pull-down
//               used.
#define BUTTONS_ACTIVE_LOW 1
