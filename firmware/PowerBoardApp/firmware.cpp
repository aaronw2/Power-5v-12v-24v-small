// PowerBoardApp - firmware update with a primary and a backup copy
#include "firmware.h"
#include "app.h"
#include "config.h"
#include "problems.h"
#include "safety.h"
#include <Preferences.h>
#include <Update.h>
#include <esp_ota_ops.h>

// The core would confirm a new firmware as soon as it starts. Return true
// so it waits: fwLoop() confirms it after the self-test.
extern "C" bool verifyRollbackLater() {
  return true;
}

static bool trial;
static uint32_t restartAt;
static bool uploading;
static size_t upSize, upDone;

static const char *stateName(esp_ota_img_states_t s) {
  switch (s) {
    case ESP_OTA_IMG_NEW:
      return "new";
    case ESP_OTA_IMG_PENDING_VERIFY:
      return "on trial";
    case ESP_OTA_IMG_VALID:
      return "confirmed";
    case ESP_OTA_IMG_INVALID:
      return "failed";
    case ESP_OTA_IMG_ABORTED:
      return "failed (rolled back)";
    default:
      return "unknown";
  }
}

String fwVersion() {
  return APP_NAME " " APP_VERSION;
}

// Each firmware writes its name into NVS under its slot when it runs, so
// the backup slot can be described later.
static String slotRecord(const esp_partition_t *p) {
  Preferences pr;
  String v;
  if (pr.begin("fw", true)) {
    v = pr.getString(p->label, "");
    pr.end();
  }
  return v;
}

struct Slot {
  const esp_partition_t *p;
  bool image;  // holds a firmware image
  String state, version;
};

static Slot slotInfo(const esp_partition_t *p) {
  Slot s{p, false, "empty", ""};
  if (!p) return s;
  esp_app_desc_t d;
  s.image = esp_ota_get_partition_description(p, &d) == ESP_OK;
  esp_ota_img_states_t st;
  if (!s.image)
    s.state = "empty";
  else if (esp_ota_get_state_partition(p, &st) == ESP_OK)
    s.state = stateName(st);
  else
    s.state = "flashed over USB";
  s.version = slotRecord(p);
  if (s.image && !s.version.length()) s.version = "unknown (never ran this app)";
  return s;
}

void fwBegin() {
  const esp_partition_t *run = esp_ota_get_running_partition();
  esp_ota_img_states_t st;
  trial = esp_ota_get_state_partition(run, &st) == ESP_OK &&
          st == ESP_OTA_IMG_PENDING_VERIFY;
  String me = fwVersion() + ", built " __DATE__ " " __TIME__;
  Preferences pr;
  if (pr.begin("fw", false)) {
    if (pr.getString(run->label, "") != me) pr.putString(run->label, me);
    pr.end();
  }
  if (trial)
    appLog("new firmware on trial in %s: confirms itself in %d s if healthy",
           run->label, FW_TRIAL_MS / 1000);
}

bool fwTrial() {
  return trial;
}

String fwConfirm() {
  if (!trial) return "";
  if (esp_ota_mark_app_valid_cancel_rollback() != ESP_OK)
    return "could not confirm the firmware";
  trial = false;
  appLog("firmware confirmed: %s is now the primary", fwVersion().c_str());
  return "";
}

void fwRestartSoon(uint32_t ms) {
  restartAt = (millis() + ms) | 1;
}

void fwLoop(bool healthy) {
  uint32_t now = millis();
  if (trial) {
    if (healthy && now >= FW_TRIAL_MS) {
      fwConfirm();
    } else if (now >= FW_TRIAL_GIVEUP_MS) {
      problem(PB_ERROR, "new firmware failed its self-test: going back to the backup");
      appAllOff();
      problemsFlush();  // the web task won't get to it
      delay(50);
      esp_ota_mark_app_invalid_rollback_and_reboot();  // restarts
    }
  }
  if (restartAt && (int32_t)(now - restartAt) >= 0) {
    appAllOff();
    problemsFlush();
    delay(50);
    ESP.restart();  // the shutdown handler holds the rails off
  }
}

String fwBootBackup() {
  const esp_partition_t *other = esp_ota_get_next_update_partition(nullptr);
  Slot s = slotInfo(other);
  if (!s.image) return "the backup slot holds no firmware";
  esp_ota_img_states_t st;
  if (esp_ota_get_state_partition(other, &st) == ESP_OK &&
      (st == ESP_OTA_IMG_INVALID || st == ESP_OTA_IMG_ABORTED))
    return "the backup firmware failed before; it won't be started";
  if (esp_ota_set_boot_partition(other) != ESP_OK)
    return "the backup firmware failed the image check";
  appLog("starting the backup firmware in %s", other->label);
  fwRestartSoon();
  return "";
}

// ---- Upload ----
String fwUploadBegin(size_t size) {
  if (uploading) return "an update is already running";
  if (trial)
    return "the running firmware is still on trial: confirm it first, or the "
           "update would overwrite the only good copy";
  const esp_partition_t *p = esp_ota_get_next_update_partition(nullptr);
  if (!p) return "no backup slot (wrong partition scheme)";
  if (size < 1024 || size > p->size)
    return "image size " + String(size) + " bytes doesn't fit the " +
           String(p->size) + "-byte slot";
  appOtaStarting();  // every output and rail off first
  if (!Update.begin(size, U_FLASH)) {
    appOtaFinished();
    return String("update: ") + Update.errorString();
  }
  uploading = true;
  upSize = size;
  upDone = 0;
  appLog("firmware upload started: %u bytes into %s", (unsigned)size, p->label);
  return "";
}

String fwUploadWrite(const uint8_t *data, size_t len) {
  if (!uploading) return "no update running";
  // Runs in the web task: loop() keeps running (and feeding the watchdogs).
  if (Update.write(const_cast<uint8_t *>(data), len) != len) {
    String e = String("write failed: ") + Update.errorString();
    fwUploadAbort();
    return e;
  }
  upDone += len;
  return "";
}

String fwUploadEnd() {
  if (!uploading) return "no update running";
  uploading = false;
  // Checks the length, the image format and the SHA-256 the build appends,
  // then selects the slot for the next boot.
  if (!Update.end(false)) {
    String e = String("image rejected: ") + Update.errorString();
    Update.abort();
    appOtaFinished();
    problem(PB_ERROR, "firmware upload failed: %s", e.c_str());
    return e;
  }
  appLog("firmware upload done: restarting into the new firmware (on trial)");
  fwRestartSoon(1000);
  return "";
}

void fwUploadAbort() {
  if (uploading) {
    Update.abort();
    uploading = false;
    appLog("firmware upload aborted: %u of %u bytes", (unsigned)upDone,
           (unsigned)upSize);
  }
  appOtaFinished();
}

bool fwUploading() {
  return uploading;
}

// ---- Reports ----
void fwJson(JsonObject o) {
  const esp_partition_t *run = esp_ota_get_running_partition();
  const esp_partition_t *other = esp_ota_get_next_update_partition(nullptr);
  o["version"] = fwVersion();
  o["built"] = __DATE__ " " __TIME__;
  o["trial"] = trial;
  if (trial) o["confirmsInS"] = millis() < FW_TRIAL_MS ? (FW_TRIAL_MS - millis()) / 1000 : 0;
  JsonObject p = o["primary"].to<JsonObject>();
  p["slot"] = run->label;
  p["state"] = trial ? "on trial" : "confirmed";
  Slot b = slotInfo(other);
  JsonObject k = o["backup"].to<JsonObject>();
  k["slot"] = other ? other->label : "";
  k["state"] = b.state;
  k["version"] = b.version;
  k["bootable"] = b.image && b.state != "failed" && b.state != "failed (rolled back)";
  o["uploading"] = uploading;
  if (uploading) {
    o["uploadBytes"] = upDone;
    o["uploadSize"] = upSize;
  }
  o["slotBytes"] = run->size;
}

String fwText() {
  const esp_partition_t *run = esp_ota_get_running_partition();
  const esp_partition_t *other = esp_ota_get_next_update_partition(nullptr);
  Slot b = slotInfo(other);
  String s = "Primary (running): " + String(run->label) + "  " + fwVersion() +
             ", built " __DATE__ " " __TIME__ +
             (trial ? "  ON TRIAL (confirms itself when healthy)" : "  confirmed") +
             "\n";
  s += "Backup: " + String(other ? other->label : "-") + "  " + b.state +
       (b.version.length() ? "  " + b.version : String("")) + "\n";
  return s;
}
