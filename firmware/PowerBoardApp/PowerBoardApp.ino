// PowerBoardApp - application firmware for the Power-5v-12v-24v-small board
//
// Web page and JSON API over the board's own Wi-Fi access point and over
// Bluetooth LE (Web Bluetooth: Chrome, Bluefy on iPhone), a menu on
// the USB Serial/JTAG port, protection with a status LED, eye LEDs with
// effects, expressions (scripts started by buttons on J205), USB-PD
// reporting, firmware updates with a backup copy, and watchdogs with a
// safety monitor on the RTC co-processor. See README.md.
//
// Board: ESP32S3 Power Small 5V/12V/36V (esp32s3-power-small), USB Mode
// "Hardware CDC and JTAG", partitions with two app slots (the board's
// default, app3M_fat9M_16MB).
#include "app.h"
#include "ble.h"
#include "board.h"
#include "config.h"
#include "console.h"
#include "firmware.h"
#include "problems.h"
#include "safety.h"
#include "scripts.h"
#include "settings.h"
#include "web.h"

void setup() {
  vTaskPrioritySet(nullptr, LOOP_TASK_PRIORITY);  // above the web task
  safetyEarly();    // stop the ULP left from before, note why we reset
  consoleBegin();
  settingsLoad();
  problemsBegin();  // counts the start; problems are kept from here on
  boardBegin();     // rails safe: 5 V on, 12 V and 36 V off
  scriptsBegin();   // expressions and the J205 buttons (may format the FAT partition)
  safetyBegin();    // watchdogs and the ULP monitor
  appBegin();       // clears the output drivers, reports a bad last reset
  problemsFlush();  // a crash at every start still leaves its entry
  fwBegin();        // firmware slots; a new firmware starts its trial
  webBegin();       // Wi-Fi and the web server run in their own task
  bleBegin();       // the API over Bluetooth, in its own task too
  consoleBanner();
}

// Protection, outputs, LEDs, console and settings. The web task shares the
// app's state through AppLock; it never holds the lock while it waits for a
// client, so this loop keeps its pace (and the safety heartbeat) whatever
// the network does.
void loop() {
  safetyLoop();
  {
    AppLock lock;
    appLoop();
    consoleLoop();
    settingsLoop();
    fwLoop(appSelfTestOk());
  }
  boardWaitEvent(LOOP_IDLE_MS);  // a fault interrupt ends the wait at once
}
