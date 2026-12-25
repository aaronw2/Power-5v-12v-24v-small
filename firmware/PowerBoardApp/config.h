// PowerBoardApp - build-time settings and hardware limits
//
// Most of these are only the defaults: the web page, the JSON API and the
// console menu change them at run time, and they are kept in flash.
#pragma once

#define APP_NAME "PowerBoardApp"
#define APP_VERSION "1.0.0"
#define API_VERSION 1  // bump when the JSON API changes incompatibly

// ---- Wi-Fi --------------------------------------------------------------------
// The board always runs its own access point. Default name: AP_PREFIX + the
// last 4 hex digits of the MAC address, e.g. "PowerBoard-1A2B".
#define AP_PREFIX "PowerBoard-"
#define DEFAULT_AP_PASSWORD "powerboard"  // 8-63 characters; change it
#define AP_CHANNEL 6
#define AP_MAX_CLIENTS 4
#define HOSTNAME "power-board"  // http://power-board.local/
#define OTA_USER "admin"        // browser upload at /update
#define DEFAULT_OTA_PASSWORD "powerboard"
#define STA_CONNECT_MS 15000  // optional station mode: time to join

// ---- Bluetooth LE -------------------------------------------------------------
// The JSON API over Bluetooth, for the web page in a browser with Web
// Bluetooth (Chrome; Bluefy on iPhone) and for apps. The board's Bluetooth
// name is the access point name. A phone pairs once with the passkey.
#define BLE_DEFAULT_ON true
#define DEFAULT_BLE_PASSKEY 123456  // 6 digits; change it
#define BLE_SERVICE_UUID "b19e0001-bb64-4a26-b949-c9070859f878"
#define BLE_RX_UUID "b19e0002-bb64-4a26-b949-c9070859f878"  // requests in
#define BLE_TX_UUID "b19e0003-bb64-4a26-b949-c9070859f878"  // replies out
#define BLE_PEERS 3              // phones connected at once (NimBLE: 3)
#define BLE_REQUEST_MAX 4096     // bytes in one request
#define BLE_SEND_TIMEOUT_MS 3000  // give up a reply the phone doesn't take
#define BLE_TASK_STACK 12288     // bytes; JSON like the web task

// ---- Sense resistors and converter limits --------------------------------------
#define R313_MOHM 24  // 12 V current sense (INA3221 channel 1, TPS55289 limit)
#define R609_MOHM 13  // 5 V current sense (INA3221 channel 2)
// 36 V converter input sense, VBUS to VBUS_S (INA3221 channel 3). The
// LM51261A uses it too: average input limit 1 V / 71.5 kOhm (R405) = about
// 3.0 A (2.3-3.7 A over its tolerances), peak switch limit 60 mV = 6 A.
#define R402_MOHM 10
#define RAIL_12V_LIMIT_MA 2000  // TPS55289 cycle-by-cycle limit
// The 5 V converter limits itself at about 3.85 A.

// ---- Voltage ranges --------------------------------------------------------------
#define RAIL_12V_MIN_MV 6000   // the fan driver U501 can shut off below 4.35 V
#define RAIL_12V_MAX_MV 12000  // the fans on this rail are 12 V parts
#define RAIL_12V_DEFAULT_MV 12000
#define RAIL_36V_MIN_V 6  // a boost can't go below its input (VBUS)
#define RAIL_36V_MAX_V 36
#define RAIL_36V_DEFAULT_V 0  // 0 = the ATRK resistor sets it (36 V)

// ---- Current limits (INA3221) ----------------------------------------------------
// Warning = the average is over it (status LED yellow).
// Critical = one 1.1 ms reading is over it: the rail is switched off (red).
// Critical must stay below the converter's own limit.
#define I12_WARN_MA 1500  // README: keep the 12 V rail at 1.5 A or less
#define I12_CRIT_MA 1900
#define I12_MAX_MA 1950
#define I5_WARN_MA 3000
#define I5_CRIT_MA 3600
#define I5_MAX_MA 3700
// 36 V converter input, from VBUS. The converter holds about 3.0 A itself,
// so critical sits above it: it catches what the converter can't limit,
// such as a short on the 36 V side, which takes VBUS through L401 and the
// high-side FET's diode even with the converter off.
#define I36_WARN_MA 2500
#define I36_CRIT_MA 4000
#define I36_MAX_MA 6000
// With the converter and the motors off, more than this into the 36 V side
// means something on +36V (J401) is drawing from VBUS.
#define I36_IDLE_MA 300

// ---- DRV81646 supply ----------------------------------------------------------------
// The DRV81646s have no logic supply of their own: U501 runs from VM1 (+12V)
// and passes the frames on to U502. No SPI clock before +12V (INA3221
// channel 1) reads at least this; VM undervoltage lockout: 4.45 V max.
#define DRV_VM_MIN_MV 5000
#define DRV_POWER_TIMEOUT_MS 500  // start-up: wait this long for +12V

// ---- Temperature (TMP102 on the board, U209) -------------------------------------
#define TEMP_WARN_C 50.0f      // status LED yellow
#define TEMP_CRIT_C 65.0f      // motors (36 V) off, LED red
#define TEMP_SHUTDOWN_C 75.0f  // fans (12 V) off too
#define TEMP_LIMIT_MIN_C 30.0f
#define TEMP_LIMIT_MAX_C 100.0f

// ---- Temperature (the ESP32-S3's own sensor) -------------------------------------
// The WROOM-1-N16R8 (octal PSRAM) is rated for -40 to 65 C air around the
// module (ESP32-S3-WROOM-1 datasheet v1.8, Tables 1-1 and 6-2), not 85 C.
// The sensor reads the chip itself, which runs warmer than that air by its
// own heat (ESP32-S3 datasheet v2.2, 4.2.2.2). These limits assume about
// 10 C: set them from a bench measurement (test plan).
#define CHIP_WARN_C 70.0f  // status LED yellow, blower full speed
#define CHIP_CRIT_C 75.0f  // motors (36 V) off, LED red
#define CHIP_HYST_C 3.0f   // the warning ends this far below its limit
#define CHIP_LIMIT_MIN_C 40.0f
#define CHIP_LIMIT_MAX_C 100.0f
// Measuring range given to the driver: 20 to 100 C, under 2 C error on the
// S3. Readings outside it still come, less exactly.
#define CHIP_RANGE_MIN_C 20
#define CHIP_RANGE_MAX_C 100

// ---- Case blower (J602) ----------------------------------------------------------
#define BLOWER_OFF_C 35.0f    // stops below this
#define BLOWER_START_C 40.0f  // minimum duty from here
#define BLOWER_FULL_C 55.0f   // maximum duty from here
#define BLOWER_MIN_PCT 25
#define BLOWER_MAX_PCT 100
#define BLOWER_BOOST_MS 30000  // full speed this long after motors start

// ---- Outputs ---------------------------------------------------------------------
// J501-J504 are on U501 (VM1 = 12 V rail): fan groups. J505-J508 are on
// U502 (VM2 = 36 V rail): motors. U502 gets its SPI data through U501, so
// the motors also need the 12 V rail on.
#define OUTPUT_COUNT 8
#define OUTPUT_STAGGER_MS 250  // turn outputs on one at a time (inrush)
#define RAIL_12V_SETTLE_MS 100
#define RAIL_36V_SETTLE_MS 400  // LM51261A soft start

// ---- LEDs (WS2812 chain on GPIO46) -----------------------------------------------
// Pixel 0 is the on-board status LED D201. The eye chain on J203 starts at
// pixel 1. If a second status LED is added in the head before the eyes,
// set the status LEDs to 0,1 and the eyes to 2,3.
#define LED_MAX 16  // longest chain the firmware drives
#define DEFAULT_STATUS_LEDS {0}
#define DEFAULT_EYE_LEDS {1, 2}
#define DEFAULT_EYE_COLOR 0x00A0FF
#define DEFAULT_EYE_BRIGHTNESS 40     // percent
#define DEFAULT_STATUS_BRIGHTNESS 15  // percent; it's bright up close
#define BLINK_MS 250                  // red blink half period on a short
#define DEFAULT_EYE_EFFECT 0          // steady (see xs::Fx in script_lang.h)
#define DEFAULT_EYE_SPEED 50          // 1-100: about 1 s per throb or blink
// Colours are sRGB values, as a colour picker shows them; the LEDs' PWM is
// linear in light. The colour maths works in light (gamma 2.2), so a colour
// keeps its hue at any brightness and looks like the picker.
#define LED_GAMMA 2.2f

// ---- Ambient light (light sensor board on J202, optional) -------------------------
// A VEML7700 at 0x10. It may be plugged in or not, at any time: the firmware
// looks for it every LIGHT_PROBE_MS while it's missing. In low light the eyes
// (and the status LEDs, if chosen) dim, smoothly: most of a change takes
// about 1 s (LIGHT_TAU_MS). Without the sensor they keep their brightness.
#define I2C_ADDR_VEML7700 0x10
#define LIGHT_MS 200          // reading interval (100 ms integration)
#define LIGHT_PROBE_MS 5000   // look for a missing sensor this often
#define LIGHT_MISSES 3        // failed readings in a row: the sensor is gone
#define LIGHT_TAU_MS 300      // smoothing time constant: 96 % after 1 s
#define LIGHT_DEFAULT_ON true
#define LIGHT_DARK_LUX 5      // at or below: the eyes at LIGHT_DARK_PCT
#define LIGHT_BRIGHT_LUX 200  // at or above: the eyes at their own brightness
#define LIGHT_DARK_PCT 25     // eye light in the dark, % of their brightness
#define LIGHT_MAX_LUX 2000    // the sensor reads up to about 2200 lx here

// ---- Buttons and expressions (J205) -----------------------------------------------
// J205 pins 2-5 (GPIO3-6) are buttons 1-4, each wired to GND (pin 6). The
// ESP32's own pull-ups hold them high. Each button can start an expression:
// a script that drives the outputs and the eyes (scripts.cpp).
#define BUTTON_PINS {3, 4, 5, 6}
#define BUTTON_COUNT 4
#define BUTTON_DEBOUNCE_MS 30
#define SCRIPT_MAX 8            // stored expressions
#define SCRIPT_NAME_MAX 20      // characters, with the ending zero
#define SCRIPT_TEXT_MAX 2000    // characters in one script
#define SCRIPT_RUN_MAX 4        // running at the same time
#define SCRIPT_FILE "/expressions.json"  // on the FAT partition (ffat)

// ---- Problem log (problems.h) ----------------------------------------------------
#define PROBLEM_FILE "/problems.log"  // on the FAT partition, one JSON object a line
#define PROBLEM_OLD "/problems.old"   // the file before, once it passed PROBLEM_FILE_MAX
#define PROBLEM_FILE_MAX 32768        // bytes, about 250 problems; then a new file
#define PROBLEM_TEXT_MAX 120          // characters in one problem
#define PROBLEM_RAM 32                // this start's newest problems, in RAM
#define PROBLEM_SHOW 100              // newest problems in GET problems
#define PROBLEM_CONSOLE 50            // newest problems the console shows
#define PROBLEM_REPEAT_MS 600000UL    // the same warning: kept again after 10 min
#define PROBLEM_MAX_PER_HOUR 60       // more are counted, not kept
#define PROBLEM_START_MS 5000         // conditions only after this: chips still starting

// ---- Timing ----------------------------------------------------------------------
#define MONITOR_MS 100      // currents, faults
#define TEMP_MS 500         // TMP102 converts at 4 Hz
#define PD_MS 1000          // USB-PD contract and status
#define WEB_TASK_STACK 12288  // bytes; the web server, JSON and uploads
#define LOOP_TASK_PRIORITY 2   // above the web task (1)
#define LOOP_IDLE_MS 2         // loop() sleeps this long unless a fault wakes it
#define SETTINGS_SAVE_MS 2000  // flash write after the last change
