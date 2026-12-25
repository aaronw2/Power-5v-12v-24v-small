// PowerBoardApp - Wi-Fi access point, web page, JSON API (v1), firmware
// upload and the Arduino IDE network port. The API is described in
// README.md.
//
// All of it runs in its own task ("web"), not in loop(): the web server
// waits up to 5 s for a slow client (HTTP_MAX_*_WAIT) and an Arduino IDE
// upload runs for many seconds, and loop() must keep protecting the board
// and feeding the safety monitor meanwhile. Each handler holds an AppLock
// only while it calls the app, never while it talks to the client.
#include "web.h"
#include "api.h"
#include "app.h"
#include "config.h"
#include "firmware.h"
#include "page.h"
#include "problems.h"
#include "safety.h"
#include "scripts.h"
#include "settings.h"
#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>

static WebServer server(80);
static volatile uint32_t wifiRestartAt;
static uint32_t staStartMs, staRetryAt;
static bool staTrying, staReported;

// The web task's copy of the Wi-Fi settings, taken under the lock.
static struct {
  String apSsid, apPass, staSsid, staPass, otaPass;
} cfg;

static void takeConfig() {
  AppLock lock;
  cfg.apSsid = apSsid();
  cfg.apPass = S.apPass;
  cfg.staSsid = S.staSsid;
  cfg.staPass = S.staPass;
  cfg.otaPass = S.otaPass;
}

// ---- Wi-Fi ----------------------------------------------------------------------------
static void wifiStart() {
  takeConfig();
  WiFi.persistent(false);
  WiFi.setHostname(HOSTNAME);
  bool sta = cfg.staSsid.length();
  WiFi.mode(sta ? WIFI_AP_STA : WIFI_AP);
  const String &ap = cfg.apSsid;
  if (WiFi.softAP(ap.c_str(), cfg.apPass.c_str(), AP_CHANNEL, 0, AP_MAX_CLIENTS))
    appLog("Wi-Fi: access point \"%s\", http://%s/ or http://%s.local/",
           ap.c_str(), WiFi.softAPIP().toString().c_str(), HOSTNAME);
  else
    problem(PB_ERROR, "Wi-Fi: access point \"%s\" failed to start", ap.c_str());
  staTrying = sta;
  staReported = false;
  if (sta) {
    WiFi.setAutoReconnect(false);
    WiFi.begin(cfg.staSsid.c_str(), cfg.staPass.c_str());
    staStartMs = millis();
  }
}

void webRestartWifi() {
  wifiRestartAt = (millis() + 500) | 1;  // let the reply go out first
}

static void staLoop() {
  uint32_t now = millis();
  if (!cfg.staSsid.length()) return;
  const char *ssid = cfg.staSsid.c_str();
  bool up = WiFi.status() == WL_CONNECTED;
  if (up && !staReported) {
    staReported = true;
    staTrying = false;
    appLog("Wi-Fi: joined \"%s\" as %s", ssid,
           WiFi.localIP().toString().c_str());
  } else if (!up && staReported) {
    staReported = false;
    staRetryAt = now + 10000;
    appLog("Wi-Fi: lost \"%s\"", ssid);
  } else if (staTrying && !up && now - staStartMs > STA_CONNECT_MS) {
    // Scanning for a network that isn't there disturbs the access point:
    // stop, and try again every 5 minutes while nobody uses the AP.
    staTrying = false;
    WiFi.disconnect(false);
    staRetryAt = now + 300000;
    appLog("Wi-Fi: \"%s\" not found; access point only", ssid);
  } else if (!staTrying && !up && staRetryAt &&
             (int32_t)(now - staRetryAt) >= 0) {
    staRetryAt = 0;
    if (WiFi.softAPgetStationNum() == 0) {
      WiFi.begin(ssid, cfg.staPass.c_str());
      staTrying = true;
      staStartMs = now;
    } else {
      staRetryAt = now + 300000;
    }
  }
}

void webJson(JsonObject o) {
  o["apSsid"] = WiFi.softAPSSID();
  o["apIp"] = WiFi.softAPIP().toString();
  o["apClients"] = WiFi.softAPgetStationNum();
  o["hostname"] = HOSTNAME ".local";
  o["staSsid"] = S.staSsid;
  bool up = WiFi.status() == WL_CONNECTED;
  o["staConnected"] = up;
  if (up) {
    o["staIp"] = WiFi.localIP().toString();
    o["staRssi"] = WiFi.RSSI();
  }
  o["otaUser"] = OTA_USER;
}

String webText() {
  String s = "Access point \"" + WiFi.softAPSSID() + "\"  http://" +
             WiFi.softAPIP().toString() + "/  (" +
             WiFi.softAPgetStationNum() + " connected)\n";
  s += "Name: http://" HOSTNAME ".local/\n";
  if (S.staSsid[0])
    s += "Network \"" + String(S.staSsid) + "\": " +
         (WiFi.status() == WL_CONNECTED
              ? "joined, http://" + WiFi.localIP().toString() + "/"
              : String("not joined")) +
         "\n";
  return s;
}

// ---- Replies -----------------------------------------------------------------------------
static void sendJson(int code, JsonDocument &d) {
  String s;
  serializeJson(d, s);
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json", s);
}

static void sendErr(int code, const String &e) {
  JsonDocument d;
  d["ok"] = false;
  d["error"] = e;
  sendJson(code, d);
}

// A POST body must be JSON with Content-Type: application/json. A browser
// can't send that to another site without asking it first (CORS preflight,
// which this server never allows), so other web pages can't send commands.
static bool jsonBody(JsonDocument &d) {
  if (!server.header("Content-Type").startsWith("application/json")) {
    sendErr(415, "Content-Type must be application/json");
    return false;
  }
  String b = server.arg("plain");
  if (!b.length()) b = "{}";
  DeserializationError e = deserializeJson(d, b);
  if (e) {
    sendErr(400, String("bad JSON: ") + e.c_str());
    return false;
  }
  return true;
}

// Firmware commands also need the update password (HTTP basic auth).
static bool otaAuth() {
  String pass;
  {
    AppLock lock;
    pass = S.otaPass;
  }
  return server.authenticate(OTA_USER, pass.c_str());
}

// ---- The API ------------------------------------------------------------------------------
// Every /api/v1/ call but the firmware upload goes to apiCall (api.cpp),
// the same as over Bluetooth.
static void handleApi() {
  String uri = server.uri();
  if (!uri.startsWith("/api/v1/")) return sendErr(404, "no such page or API call");
  String path = uri.substring(8);
  bool post = server.method() == HTTP_POST;
  if (!post && server.method() != HTTP_GET) return sendErr(405, "use GET or POST");
  JsonDocument body;
  if (post && !jsonBody(body)) return;
  bool fw = apiNeedsUpdatePassword(post, path) && otaAuth();
  JsonDocument out;
  int code = apiCall(post, path, body.as<JsonVariantConst>(), fw, "web page or app", out);
  sendJson(code, out);
}

// Firmware upload: POST /api/v1/firmware, Content-Type:
// application/octet-stream, basic auth, body = the .bin file.
static String upErr;
static bool upAuth;

static void uploadData() {
  // The core calls this for raw bodies; refuse multipart forms here.
  if (!server.header("Content-Type").startsWith("application/octet-stream")) {
    upAuth = true;  // report this, not the password
    upErr = "Content-Type must be application/octet-stream";
    return;
  }
  HTTPRaw &r = server.raw();
  if (r.status == RAW_START) {
    upErr = "";
    upAuth = otaAuth();
    if (upAuth) {
      AppLock lock;
      upErr = fwUploadBegin(server.clientContentLength());
    }
  } else if (!upAuth || upErr.length()) {
    // ignore the rest of the body
  } else if (r.status == RAW_WRITE) {
    upErr = fwUploadWrite(r.buf, r.currentSize);  // flash only: no lock
  } else if (r.status == RAW_END) {
    AppLock lock;
    upErr = fwUploadEnd();
  } else {
    AppLock lock;
    fwUploadAbort();
    upErr = "upload aborted";
  }
}

static void uploadDone() {
  if (!upAuth) return sendErr(401, "wrong or missing update password");
  if (upErr.length()) return sendErr(400, upErr);
  JsonDocument d;
  d["ok"] = true;
  d["restarting"] = true;
  sendJson(200, d);
}

// ---- Task ------------------------------------------------------------------------------------
static void webPoll() {
  if (wifiRestartAt && (int32_t)(millis() - wifiRestartAt) >= 0) {
    wifiRestartAt = 0;
    appLog("Wi-Fi: restarting with the new settings");
    WiFi.softAPdisconnect(true);
    WiFi.disconnect(true);
    delay(100);
    wifiStart();
    ArduinoOTA.end();
    ArduinoOTA.setPassword(cfg.otaPass.c_str());
    ArduinoOTA.begin();
  }
  server.handleClient();
  ArduinoOTA.handle();  // an IDE upload runs inside this call
  staLoop();
  scriptsSaveIfDirty();   // flash writes here, not in loop()
  problemsSaveIfDirty();
}

static void webTask(void *) {
  for (;;) {
    webPoll();
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}

// ---- Setup ---------------------------------------------------------------------------------
void webBegin() {
  wifiStart();

  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(cfg.otaPass.c_str());
  // These run in the web task; loop() keeps running during the upload.
  ArduinoOTA.onStart([]() {
    AppLock lock;
    appOtaStarting();
    appLog("Arduino IDE upload started");
  });
  ArduinoOTA.onEnd([]() { appLog("Arduino IDE upload done: restarting (new firmware on trial)"); });
  ArduinoOTA.onError([](ota_error_t e) {
    AppLock lock;
    problem(PB_ERROR, "Arduino IDE upload failed (error %d)%s", (int)e,
            fwTrial() ? ": confirm the running firmware first" : "");
    appOtaFinished();
  });
  ArduinoOTA.begin();  // also starts mDNS
  MDNS.addService("http", "tcp", 80);
  // Phone apps can find boards by browsing for _powerboard._tcp.
  MDNS.addService("powerboard", "tcp", 80);
  MDNS.addServiceTxt("powerboard", "tcp", "api", "/api/v1");
  MDNS.addServiceTxt("powerboard", "tcp", "version", APP_VERSION);

  const char *headers[] = {"Content-Type"};
  server.collectHeaders(headers, 1);

  server.on("/", HTTP_GET, []() { server.send_P(200, "text/html", PAGE); });
  server.on("/update", HTTP_GET, []() {
    server.sendHeader("Location", "/#firmware");
    server.send(302, "text/plain", "");
  });
  // Registered before the catch-all, which sends the rest to handleApi.
  server.on("/api/v1/firmware", HTTP_POST, uploadDone, uploadData);
  server.onNotFound(handleApi);
  server.begin();

  // Same core and a lower priority than loop() (priority 2): loop() takes
  // the CPU back as soon as a fault interrupt wakes it.
  xTaskCreatePinnedToCore(webTask, "web", WEB_TASK_STACK, nullptr, 1, nullptr,
                          ARDUINO_RUNNING_CORE);
}
