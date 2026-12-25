// PowerBoardApp - the JSON API (v1), the same for Wi-Fi and Bluetooth.
// Each call holds an AppLock only while it calls the app; the reply is
// sent by the caller afterwards.
#include "api.h"
#include "app.h"
#include "ble.h"
#include "firmware.h"
#include "problems.h"
#include "scripts.h"
#include "web.h"

// ---- Replies -------------------------------------------------------------------------------
static int ok(JsonDocument &o) {
  o["ok"] = true;
  return 200;
}

static int fail(JsonDocument &o, int code, const String &e) {
  o["ok"] = false;
  o["error"] = e;
  return code;
}

static int reply(JsonDocument &o, const String &e) {
  return e.length() ? fail(o, 409, e) : ok(o);
}

static void network(JsonDocument &d) {
  JsonObject n = d["network"].to<JsonObject>();
  webJson(n);
  bleJson(n["ble"].to<JsonObject>());
}

// ---- GET -----------------------------------------------------------------------------------
static int getCall(const String &p, JsonDocument &o) {
  if (p == "problems") {  // reads flash: takes the lock only for its last part
    problemsJson(o);
    return 200;
  }
  AppLock lock;
  if (p == "info") {
    appInfoJson(o);
    network(o);
  } else if (p == "status") {
    appStatusJson(o);
    network(o);
  } else if (p == "config") {
    appConfigJson(o);
  } else if (p == "log") {
    appLogJson(o);
  } else if (p == "firmware") {
    fwJson(o.to<JsonObject>());
  } else if (p == "scripts") {
    scriptsJson(o);
  } else {
    return fail(o, 404, "no such API call");
  }
  return 200;
}

// ---- POST ----------------------------------------------------------------------------------
static int railsCall(JsonVariantConst d, JsonDocument &o) {
  String r = d["rail"] | "";
  Rail rail = r == "5v" ? RAIL_5V : r == "12v" ? RAIL_12V : r == "36v" ? RAIL_36V : RAIL_COUNT;
  if (rail == RAIL_COUNT) return fail(o, 400, "rail: \"5v\", \"12v\" or \"36v\"");
  if (!d["on"].isNull() && !d["on"].is<bool>())
    return fail(o, 400, "\"on\" must be true or false");
  String e;
  AppLock lock;
  if (!d["mv"].isNull())
    e = rail == RAIL_12V ? appSet12Mv(d["mv"].as<uint32_t>()) : "\"mv\" is for the 12v rail";
  if (!e.length() && !d["v"].isNull())
    e = rail == RAIL_36V ? appSet36V(d["v"].as<int>()) : "\"v\" is for the 36v rail";
  if (!e.length() && !d["on"].isNull()) e = appSetRail(rail, d["on"].as<bool>());
  return reply(o, e);
}

static int outputsCall(JsonVariantConst d, JsonDocument &o) {
  if (!d["on"].is<bool>()) return fail(o, 400, "\"on\" must be true or false");
  bool on = d["on"];
  AppLock lock;
  if (d["id"].is<int>()) return reply(o, appSetOutput(d["id"].as<int>() - 1, on));
  if (d["group"].is<const char *>()) return reply(o, appSetGroup(d["group"].as<String>(), on));
  return fail(o, 400, "give \"id\" (1-8) or \"group\" (\"fans\", \"motors\", \"all\")");
}

static int eyesCall(JsonVariantConst d, JsonDocument &o) {
  String err;
  AppLock lock;
  return appApplyEyes(d, err) ? ok(o) : fail(o, 400, err);
}

static int configCall(JsonVariantConst d, JsonDocument &o) {
  String err;
  bool wifi;
  {
    AppLock lock;
    if (!appApplyConfig(d, err, wifi)) return fail(o, 400, err);
  }
  if (wifi) webRestartWifi();
  o["ok"] = true;
  o["wifiRestart"] = wifi;
  return 200;
}

// The request takes seconds with every output off: loop() runs it, and the
// result shows in GET status (usbPd.lastRequest).
static int pdCall(JsonVariantConst d, JsonDocument &o) {
  String e;
  {
    AppLock lock;
    e = appPdRequestLater(d["mv"] | 0, d["save"] | false);
  }
  if (e.length()) return fail(o, 409, e);
  o["ok"] = true;
  o["pending"] = true;
  return 202;
}

static int scriptSaveCall(JsonVariantConst d, JsonDocument &o) {
  if (!d["name"].is<const char *>() || !d["text"].is<const char *>())
    return fail(o, 400, "give \"name\" and \"text\", and \"id\" (0 = new) and \"button\"");
  int id = d["id"] | 0;
  String e;
  {
    AppLock lock;
    e = scriptSave(id, d["name"].as<String>(), d["button"] | 0, d["text"].as<String>());
  }
  if (e.length()) return fail(o, 400, e);
  o["ok"] = true;
  o["id"] = id;
  return 200;
}

bool apiNeedsUpdatePassword(bool post, const String &p) {
  return post && (p == "firmware/confirm" || p == "firmware/backup");
}

static int postCall(const String &p, JsonVariantConst d, bool fwAuthed, const char *by,
                JsonDocument &o) {
  if (apiNeedsUpdatePassword(true, p) && !fwAuthed)
    return fail(o, 401, "wrong or missing update password");
  if (p == "config") return configCall(d, o);
  if (p == "outputs") return outputsCall(d, o);
  if (p == "rails") return railsCall(d, o);
  if (p == "eyes") return eyesCall(d, o);
  if (p == "pd") return pdCall(d, o);
  if (p == "scripts") return scriptSaveCall(d, o);
  if (p == "firmware")
    return fail(o, 400, "a firmware upload needs Wi-Fi: send the .bin to POST /api/v1/firmware");
  if (p == "clock") {  // the phone's time, so that problems get a date
    uint32_t t = d["unix"] | 0u;
    if (t < 1600000000u) return fail(o, 400, "\"unix\": seconds since 1970 (UTC)");
    problemsSetClock(t);
    return ok(o);
  }

  AppLock lock;
  if (p == "faults/clear") appClearFaults();
  else if (p == "alloff") appAllOff();
  else if (p == "estop") appEmergencyStop();
  else if (p == "reboot") fwRestartSoon();
  else if (p == "ble/forget") bleForgetAll();
  else if (p == "problems/clear") problemsClear();
  else if (p == "firmware/confirm") return reply(o, fwConfirm());
  else if (p == "firmware/backup") return reply(o, fwBootBackup());
  else if (p == "scripts/check") {
    String e = scriptCheck(d["text"] | "");
    return e.length() ? fail(o, 400, e) : ok(o);
  } else if (p == "scripts/run") return reply(o, scriptRun(d["id"] | 0, d["hold"] | false, by));
  else if (p == "scripts/release") return reply(o, scriptRelease(d["id"] | 0));
  else if (p == "scripts/stop") return reply(o, scriptStop(d["id"] | 0));
  else if (p == "scripts/delete") return reply(o, scriptDelete(d["id"] | 0));
  else return fail(o, 404, "no such API call");
  return ok(o);
}

int apiCall(bool isPost, const String &path, JsonVariantConst body, bool fwAuthed,
            const char *by, JsonDocument &out) {
  return isPost ? postCall(path, body, fwAuthed, by, out) : getCall(path, out);
}
