// PowerBoardTest - Wi-Fi, web page, OTA (Arduino IDE network port + browser
// upload)
#include "web.h"
#include "hw.h"
#include "power.h"
#include "tests.h"
#include "config.h"
#include <WiFi.h>
#include <WebServer.h>
#include <HTTPUpdateServer.h>
#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <Preferences.h>

static WebServer server(80);
static HTTPUpdateServer httpUpdater;
static bool otaActive = false;

static const char PAGE[] PROGMEM = R"HTML(<!DOCTYPE html>
<html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Power board test</title>
<style>
body{font-family:system-ui,Arial,sans-serif;margin:16px;max-width:980px;
 color:#222}
h1{font-size:20px;margin:0 0 4px}h2{font-size:16px;margin:18px 0 6px}
table{border-collapse:collapse;width:100%}
td,th{border-bottom:1px solid #ddd;padding:4px 6px;text-align:left;
 font-size:14px;vertical-align:top}
.PASS{color:#070;font-weight:600}.FAIL{color:#c00;font-weight:600}
.RUNNING{color:#06c;font-weight:600}.SKIPPED,.NOT{color:#888}
button{padding:5px 10px;margin:2px;font-size:14px}
.dot{display:inline-block;width:12px;height:12px;border-radius:6px;
 border:1px solid #999;vertical-align:middle}
#prompt{background:#ffe9a8;padding:8px;font-weight:600;display:none}
pre{background:#f4f4f4;padding:8px;font-size:12px;max-height:260px;
 overflow:auto}
.on{background:#bfe8bf}.muted{color:#777;font-size:13px}
</style></head><body>
<h1>Power-5v-12v-24v board test</h1><div class="muted" id="info"></div>
<div id="prompt"></div>
<h2>Tests</h2>
<button onclick="run('all')">Run all</button>
<button onclick="run('quick')">Quick run (no buttons)</button>
<button onclick="post('/api/alloff')">All off</button> <span id="busy"></span>
<table id="tests"></table>
<h2>Manual control <span class="muted">(disabled while a test runs)</span>
</h2>
<div id="rails"></div>
<div id="outs" style="margin-top:6px"></div>
<div style="margin-top:6px">LED
 <input type="color" id="col" value="#101010" onchange="led()">
 <span class="dot" id="ledDot"></span></div>
<h2>Status</h2><table id="status"></table>
<h2>Firmware</h2><div>Version <span id="ver"></span> -
 <a href="/update">upload new firmware (.bin)</a></div>
<h2>Log</h2><pre id="log"></pre>
<script>
let S={};
const $=id=>document.getElementById(id);
function post(u){
 return fetch(u,{method:'POST'}).then(r=>r.text())
  .then(t=>{if(t!='ok')alert(t);poll();});
}
function run(t){post('/api/run?test='+t);}
function led(){post('/api/led?rgb='+$('col').value.substring(1));}
function poll(){
 fetch('/api/status').then(r=>r.json()).then(s=>{S=s;draw();});
}
function dot(c){return `<span class="dot" style="background:${c}"></span>`;}
function draw(){
 let s=S,dis=s.busy?'disabled':'';
 $('info').textContent=s.net;
 $('ver').textContent=s.version;
 let p=$('prompt');
 p.style.display=s.prompt?'block':'none';
 p.textContent=s.prompt;
 $('busy').textContent=s.busy?'running...':'';
 let h='<tr><th>#</th><th>Test</th><th>Result</th><th>ms</th>'+
  '<th>Details</th><th></th></tr>';
 s.tests.forEach((t,i)=>{
  h+=`<tr><td>${dot('#'+t.color)} ${i+1}</td><td>${t.name}</td>`+
   `<td class="${t.state.split(' ')[0]}">${t.state}</td>`+
   `<td>${t.ms||''}</td><td>${t.msg}</td>`+
   `<td><button ${dis} onclick="run('${t.id}')">Run</button></td></tr>`;
 });
 $('tests').innerHTML=h;
 h='';
 s.rails.forEach(r=>{
  let u=`/api/rail?r=${r.name}&on=${r.en?0:1}`;
  h+=`<button class="${r.en?'on':''}" ${dis} onclick="post('${u}')">`+
   `${r.name} ${r.en?'ON':'off'}</button> PG `+
   `${dot(r.good?'#0c0':'#ccc')} &nbsp; `;
 });
 $('rails').innerHTML=h;
 h='Outputs: ';
 for(let c=0;c<8;c++){
  let on=(s.outs>>c)&1,u=`/api/out?ch=${c+1}&on=${on?0:1}`;
  h+=`<button class="${on?'on':''}" ${dis} onclick="post('${u}')">`+
   `J${501+c}</button>`;
 }
 h+=' fault pin '+dot(s.drvFault?'#c00':'#ccc');
 $('outs').innerHTML=h;
 $('ledDot').style.background='#'+s.led;
 h='';
 for(const k in s.status)
  h+=`<tr><td>${k}</td><td>${s.status[k]}</td></tr>`;
 $('status').innerHTML=h;
 $('log').textContent=s.log;
}
poll();setInterval(poll,1000);
</script></body></html>)HTML";

static String jsonEsc(const String &s) {
  String o;
  o.reserve(s.length() + 8);
  for (char c : s) {
    if (c == '"' || c == '\\') {
      o += '\\';
      o += c;
    } else if (c == '\n')
      o += "\\n";
    else if ((uint8_t)c < 0x20)
      o += ' ';
    else
      o += c;
  }
  return o;
}

static String hex6(uint32_t v) {
  char b[8];
  snprintf(b, sizeof b, "%06X", (unsigned)(v & 0xFFFFFF));
  return b;
}

String netDescription() {
  if (WiFi.status() == WL_CONNECTED)
    return "Wi-Fi " + WiFi.SSID() + "  http://" + WiFi.localIP().toString() +
           "/  (http://" HOSTNAME ".local/)";
  if (WiFi.getMode() & WIFI_AP)
    return "Access point " + WiFi.softAPSSID() +
           " (password " AP_PASSWORD ")  http://" + WiFi.softAPIP().toString() +
           "/";
  return "no network";
}

static void handleStatus() {
  static const char *stateNames[] = {"NOT RUN", "RUNNING", "PASS", "FAIL",
                                     "SKIPPED"};
  String j = "{\"version\":\"" FW_VERSION " (" __DATE__ " " __TIME__
             ")\",\"net\":\"" +
             jsonEsc(netDescription()) + "\"";
  j += ",\"busy\":" + String(testsBusy() ? "true" : "false");
  j += ",\"prompt\":\"" + jsonEsc(testsPrompt()) + "\",\"tests\":[";
  for (int i = 0; i < TEST_COUNT; i++) {
    if (i) j += ',';
    j += "{\"id\":\"" + String(TESTS[i].id) + "\",\"name\":\"" + TESTS[i].name +
         "\",\"color\":\"" + hex6(TESTS[i].color) + "\",\"state\":\"" +
         stateNames[results[i].state] + "\",\"ms\":" + results[i].ms +
         ",\"msg\":\"" + jsonEsc(results[i].msg) + "\"}";
  }
  j += "],\"rails\":[";
  for (int r = 0; r < RAIL_COUNT; r++) {
    if (r) j += ',';
    j += "{\"name\":\"" + String(RAILS[r].name) +
         "\",\"en\":" + (railEnabled((Rail)r) ? "true" : "false") +
         ",\"good\":" + (railGood((Rail)r) ? "true" : "false") + "}";
  }
  j += "],\"outs\":" + String(drv.commanded()) +
       ",\"drvFault\":" + (drv.faultPinActive() ? "true" : "false");
  j += ",\"led\":\"" + hex6(ledGet()) + "\",\"status\":{";
  float t;
  j += "\"Board temperature\":\"" +
       (tmp102Read(t) ? String(t, 1) + " C" : String("read failed")) + "\"";
  j += ",\"12V rail (U302)\":\"" + monText(MON_12V) + "\"";
  j += ",\"5V rail (U302)\":\"" + monText(MON_5V) + "\"";
  j += ",\"36V input from VBUS (U302)\":\"" + monText(MON_36IN) + "\"";
  Contract c;
  bool pdOk = false;
  if (!testsBusy()) {
    I2CGuard g;
    pdOk = pd.contract(c);
  }
  if (pdOk) {
    j += ",\"VBUS (CYPD3177)\":\"" + String(c.vbusMv / 1000.0f, 1) + " V\"";
    j += ",\"PD contract\":\"" +
         (c.pd ? String(c.mv / 1000.0f, 1) + " V / " +
                     String(c.ma / 1000.0f, 2) + " A"
               : String("none")) +
         "\"";
    if (pd.maxSourcePowerMw())
      j += ",\"PD source max\":\"" +
           String(pd.maxSourceVoltageMv() / 1000.0f, 1) + " V, " +
           String(pd.maxSourcePowerMw() / 1000.0f, 0) + " W\"";
  }
  if (!testsBusy() && boost.isEnabled()) {
    I2CGuard g;
    LM51261A::Registers r;
    if (boost.readAll(r))
      j += ",\"36V boost (LM51261A)\":\"" +
           String(LM51261A::stateName(r.state)) + ", " +
           LM51261A::statusString(r.status) + "\"";
  }
  j += ",\"VBUS switch (NX20P5090 ACK)\":\"" +
       String(digitalRead(GPIO_USBC_PWR) == LOW ? "on" : "off") + "\"";
  String b;
  for (int i = 0; i < 4; i++)
    b += String("J205-") + (i + 2) + (buttonDown(i) ? ":DOWN " : ":up ");
  b += bootDown() ? "BOOT:DOWN" : "BOOT:up";
  j += ",\"Buttons\":\"" + b + "\"";
  j += ",\"Free heap / PSRAM\":\"" + String(ESP.getFreeHeap() / 1024) +
       " KB / " + String(ESP.getFreePsram() / 1024) + " KB\"";
  j += ",\"Uptime\":\"" + String(millis() / 1000) + " s\"}";
  j += ",\"log\":\"" + jsonEsc(logText()) + "\"}";
  server.send(200, "application/json", j);
}

static bool manualAllowed() {
  if (testsBusy()) {
    server.send(409, "text/plain", "a test is running");
    return false;
  }
  return true;
}

static void handleRun() {
  String t = server.arg("test");
  bool ok;
  if (t == "all")
    ok = testsStart(-1, true, true);
  else if (t == "quick")
    ok = testsStart(-1, false, true);
  else {
    int i = testsFindId(t);
    if (i < 0) {
      server.send(400, "text/plain", "unknown test");
      return;
    }
    ok = testsStart(i, true, true);
  }
  server.send(ok ? 200 : 409, "text/plain", ok ? "ok" : "a test is running");
}

static void handleRail() {
  if (!manualAllowed()) return;
  String r = server.arg("r");
  bool on = server.arg("on") == "1";
  for (int i = 0; i < RAIL_COUNT; i++)
    if (r.equalsIgnoreCase(RAILS[i].name)) {
      if (!on && (i == RAIL_12V || i == RAIL_36V) && driversPowered()) drv.allOff();
      railSet((Rail)i, on);
      logf("manual: %s rail %s", RAILS[i].name, on ? "on" : "off");
      server.send(200, "text/plain", "ok");
      return;
    }
  server.send(400, "text/plain", "unknown rail");
}

static void handleOut() {
  if (!manualAllowed()) return;
  int ch = server.arg("ch").toInt();
  if (ch < 1 || ch > 8) {
    server.send(400, "text/plain", "ch 1..8");
    return;
  }
  if (!driversPowered()) {
    server.send(409, "text/plain",
                "turn on the 12V rail first (+12V powers U501, which passes "
                "the frames to U502)");
    return;
  }
  drv.set(ch - 1, server.arg("on") == "1");
  logf("manual: J%d %s", 500 + ch, server.arg("on") == "1" ? "on" : "off");
  server.send(200, "text/plain", "ok");
}

static void handleLed() {
  if (!manualAllowed()) return;
  ledSet(strtoul(server.arg("rgb").c_str(), nullptr, 16));
  server.send(200, "text/plain", "ok");
}

static void handleAllOff() {
  if (!manualAllowed()) return;
  safeState();
  ledSet(LED_IDLE);
  logf("manual: all off");
  server.send(200, "text/plain", "ok");
}

void netSaveCredentials(const String &ssid, const String &pass) {
  Preferences pr;
  pr.begin("net", false);
  pr.putString("ssid", ssid);
  pr.putString("pass", pass);
  pr.end();
}

void netBegin() {
  Preferences pr;
  pr.begin("net", true);
  String ssid = pr.getString("ssid", WIFI_SSID);
  String pass = pr.getString("pass", WIFI_PASSWORD);
  pr.end();

  WiFi.setHostname(HOSTNAME);
  bool connected = false;
  if (ssid.length()) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid.c_str(), pass.c_str());
    logf("Wi-Fi: joining %s ...", ssid.c_str());
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < WIFI_CONNECT_MS)
      delay(100);
    connected = WiFi.status() == WL_CONNECTED;
    if (!connected) logf("Wi-Fi: could not join %s", ssid.c_str());
  }
  if (!connected) {
    uint8_t mac[6];
    WiFi.macAddress(mac);
    char apName[24];
    snprintf(apName, sizeof apName, "PowerBoard-%02X%02X", mac[4], mac[5]);
    WiFi.mode(WIFI_AP);
    WiFi.softAP(apName, AP_PASSWORD);
  }
  logf("Network: %s", netDescription().c_str());

  MDNS.begin(HOSTNAME);

  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASSWORD);
  ArduinoOTA.onStart([]() {
    otaActive = true;
    safeState();
    ledSet(0x00FFFF);
    logf("OTA: update started");
  });
  ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
    static uint8_t last = 0;
    uint8_t pct = done * 100 / total;
    if (pct / 10 != last / 10) {
      last = pct;
      ledSet(pct / 10 % 2 ? 0x00FFFF : 0x002020);
    }
  });
  ArduinoOTA.onEnd([]() {
    ledSet(LED_PASS);
    logf("OTA: done, rebooting");
  });
  ArduinoOTA.onError([](ota_error_t e) {
    otaActive = false;
    ledSet(LED_FAIL);
    logf("OTA: error %u", e);
  });
  ArduinoOTA.begin();

  server.on("/", HTTP_GET, []() { server.send_P(200, "text/html", PAGE); });
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/run", HTTP_POST, handleRun);
  server.on("/api/rail", HTTP_POST, handleRail);
  server.on("/api/out", HTTP_POST, handleOut);
  server.on("/api/led", HTTP_POST, handleLed);
  server.on("/api/alloff", HTTP_POST, handleAllOff);
  httpUpdater.setup(&server, "/update", OTA_USER, OTA_PASSWORD);
  server.begin();
  MDNS.addService("http", "tcp", 80);
}

void netLoop() {
  ArduinoOTA.handle();
  if (!otaActive) server.handleClient();
}
