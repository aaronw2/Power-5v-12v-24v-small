// PowerBoardApp - firmware update with a primary and a backup copy
//
// The flash has two 3 MB firmware slots (app0, app1). The running one is the
// primary; the other holds the previous firmware as the backup. An update
// is written into the backup slot and checked (size, image format,
// SHA-256), then the board restarts into it "on trial":
//  - it confirms itself after FW_TRIAL_MS if the self-test passes (sensors
//    and current monitor answer, loop running, watchdogs fed);
//  - if it crashes, hangs (watchdog) or restarts before that, the
//    bootloader starts the previous firmware again (rollback);
//  - if the self-test still fails at FW_TRIAL_GIVEUP_MS, it rolls back.
// The old firmware stays in its slot until the next update, so it can be
// started again by hand ("boot backup").
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

#define FW_TRIAL_MS 30000
#define FW_TRIAL_GIVEUP_MS 120000

void fwBegin();             // after settingsLoad()
void fwLoop(bool healthy);  // healthy = the self-test passes now
bool fwTrial();             // running a new firmware not yet confirmed
String fwConfirm();         // confirm the running firmware now
String fwBootBackup();      // start the backup firmware (restarts)
void fwRestartSoon(uint32_t ms = 800);

// Upload, from the web page, the JSON API or the Arduino IDE. "" = done.
String fwUploadBegin(size_t size);
String fwUploadWrite(const uint8_t *data, size_t len);
String fwUploadEnd();  // checks the image, selects it, restarts soon
void fwUploadAbort();
bool fwUploading();

String fwVersion();  // "PowerBoardApp 1.0.0"
void fwJson(JsonObject o);
String fwText();
