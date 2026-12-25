// PowerBoardApp - the JSON API over Bluetooth LE, for the web page in a
// browser with Web Bluetooth (Chrome on Android and computers, Bluefy on
// iPhone) and for apps. The calls are the same as over Wi-Fi (api.cpp).
//
// One GATT service (BLE_SERVICE_UUID). The phone writes a request to RX and
// the board answers on TX (notifications). Writing RX needs an encrypted,
// authenticated link: the phone pairs once with the 6-digit passkey from
// the settings, and the bond is kept. One request at a time per phone:
//   request: {"id":7,"m":"GET"|"POST","p":"status","b":{...},"pw":"..."} + "\n"
//            written in pieces of any size (the page uses 180 bytes)
//   reply:   <HTTP status> <id> <JSON> + "\n", in notifications of MTU-3 bytes
// "id" (a number, 0 if missing) comes back in the reply, so a reply that
// comes after the phone stopped waiting can't be taken for the next one.
// "b" is the POST body. "pw" is the update password, needed only for
// firmware/confirm and firmware/backup. Firmware uploads need Wi-Fi.
//
// The BLE stack calls back on its own task (NimBLE host, core 0). Those
// callbacks only collect bytes and hand whole requests and events to the
// "ble" task, which runs them like the web task does (the AppLock only
// inside apiCall), sends the reply and changes the stack's settings.
#include "ble.h"
#include "api.h"
#include "app.h"
#include "config.h"
#include "problems.h"
#include "scripts.h"
#include "settings.h"
#include <BLE.h>

static const char *BY = "Bluetooth";  // who runs an expression

enum EventKind : uint8_t { EV_REQUEST, EV_TOO_LONG, EV_CONNECTED, EV_DISCONNECTED, EV_PAIRED, EV_PAIR_FAILED };
struct BleEvent {
  EventKind kind;
  uint16_t conn;
  String *text;  // EV_REQUEST: the request line, owned by the event
};

// A request being received, per phone. NimBLE host task only.
static struct Peer {
  bool used;
  uint16_t conn;
  bool overflow;  // too long: drop the rest up to "\n"
  String buf;
} peers[BLE_PEERS];

static QueueHandle_t events;
static volatile bool started;  // the stack and the service are set up
static volatile uint32_t applyAt, forgetAt;
static uint32_t passkeyNow;
static String name;
static BLEServer server;
static BLECharacteristic tx;

// ---- Stack callbacks (NimBLE host task) ----------------------------------------------------------
static void queueEvent(EventKind k, uint16_t conn, String *text = nullptr) {
  BleEvent ev{k, conn, text};
  if (xQueueSend(events, &ev, 0) != pdTRUE) delete text;  // full: dropped
}

static Peer *peerFor(uint16_t conn) {
  for (Peer &p : peers)
    if (p.used && p.conn == conn) return &p;
  for (Peer &p : peers)
    if (!p.used) {
      p.used = true;
      p.conn = conn;
      p.overflow = false;
      p.buf = String();
      return &p;
    }
  return nullptr;
}

static void onRx(BLECharacteristic &chr, const BLEConnInfo &conn) {
  size_t n = 0;
  const char *d = (const char *)chr.getValue(&n);
  Peer *p = peerFor(conn.getHandle());
  if (!p || !d) return;
  while (n) {
    const char *nl = (const char *)memchr(d, '\n', n);
    size_t k = nl ? nl - d : n;
    if (!p->overflow) {
      if (p->buf.length() + k > BLE_REQUEST_MAX) {
        p->overflow = true;
        p->buf = String();
      } else {
        p->buf.concat(d, k);
      }
    }
    if (!nl) break;
    if (p->overflow)
      queueEvent(EV_TOO_LONG, p->conn);
    else
      queueEvent(EV_REQUEST, p->conn, new String(std::move(p->buf)));
    p->buf = String();
    p->overflow = false;
    d = nl + 1;
    n -= k + 1;
  }
}

// ---- Replies (ble task) ----------------------------------------------------------------------------
// Notifications of MTU-3 bytes. When the stack's buffers are full it says
// so, and the piece is sent again a little later.
static void sendReply(uint16_t conn, const String &s) {
  uint16_t mtu = server.getPeerMTU(conn);
  size_t piece = mtu > 23 ? mtu - 3 : 20;
  const uint8_t *d = (const uint8_t *)s.c_str();
  for (size_t i = 0; i < s.length();) {
    size_t k = min(piece, s.length() - i);
    uint32_t t0 = millis();
    for (;;) {
      BTStatus st = tx.notify(conn, d + i, k);
      if (st) break;
      // InvalidState: gone, or not listening for replies
      if (st == BTStatus::InvalidState || millis() - t0 > BLE_SEND_TIMEOUT_MS) return;
      vTaskDelay(pdMS_TO_TICKS(5));
    }
    i += k;
  }
}

static void runRequest(const BleEvent &ev) {
  JsonDocument out;
  int code;
  uint32_t id = 0;
  if (ev.kind == EV_TOO_LONG) {
    out["ok"] = false;
    out["error"] = "request too long (" + String(BLE_REQUEST_MAX) + " bytes at most)";
    code = 413;
  } else {
    JsonDocument req;
    DeserializationError e = deserializeJson(req, *ev.text);
    delete ev.text;
    id = req["id"] | 0;
    String m = req["m"] | "GET", p = req["p"] | "";
    if (p.startsWith("/api/v1/")) p.remove(0, 8);
    if (e) {
      out["ok"] = false;
      out["error"] = String("bad JSON: ") + e.c_str();
      code = 400;
    } else if (m != "GET" && m != "POST") {
      out["ok"] = false;
      out["error"] = "\"m\": \"GET\" or \"POST\"";
      code = 405;
    } else {
      bool isPost = m == "POST", fw = false;
      if (apiNeedsUpdatePassword(isPost, p)) {
        String pass;
        {
          AppLock lock;
          pass = S.otaPass;
        }
        fw = req["pw"].is<const char *>() && pass == req["pw"].as<const char *>();
      }
      code = apiCall(isPost, p, req["b"], fw, BY, out);
    }
  }
  String json;  // serializeJson() empties the String it writes to
  serializeJson(out, json);
  String s = String(code) + " " + id + " " + json + '\n';
  sendReply(ev.conn, s);
}

// ---- The stack (ble task) --------------------------------------------------------------------------
static void disconnectAll() {
  for (const BLEConnInfo &c : server.getConnections()) server.disconnect(c.getHandle());
}

static void advertiseOn(bool on) {
  BLEAdvertising adv = BLE.getAdvertising();
  server.advertiseOnDisconnect(on);
  if (!on)
    adv.stop();
  else if (!adv.isAdvertising() && server.getConnectedCount() < BLE_PEERS)
    adv.start();
}

static bool startStack(uint32_t passkey) {
  {
    AppLock lock;
    name = apSsid();
  }
  BTStatus st = BLE.begin(name);
  if (!st) {
    problem(PB_ERROR, "Bluetooth: failed to start (%s)", st.toString());
    return false;
  }
  BLESecurity sec = BLE.getSecurity();
  sec.setStaticPassKey(passkey);
  sec.setIOCapability(BLEIOCapability::DisplayOnly);  // the phone asks for the passkey
  sec.setAuthenticationMode(true, true, true);         // bond, MITM, secure connections
  sec.onAuthenticationComplete([](const BLEConnInfo &c, bool ok) {
    queueEvent(ok ? EV_PAIRED : EV_PAIR_FAILED, c.getHandle());
  });
  passkeyNow = passkey;

  server = BLE.createServer();
  server.onConnect([](BLEServer &, const BLEConnInfo &c) { queueEvent(EV_CONNECTED, c.getHandle()); });
  server.onDisconnect([](BLEServer &, const BLEConnInfo &c, uint8_t) {
    for (Peer &p : peers)
      if (p.used && p.conn == c.getHandle()) {
        p.used = false;
        p.buf = String();
      }
    queueEvent(EV_DISCONNECTED, c.getHandle());
  });
  BLEService svc = server.createService(BLEUUID(BLE_SERVICE_UUID));
  BLECharacteristic rx = svc.createCharacteristic(BLEUUID(BLE_RX_UUID), BLEProperty::Write,
                                                  BLEPermission::WriteAuthenticated);
  rx.onWrite(onRx);
  tx = svc.createCharacteristic(BLEUUID(BLE_TX_UUID), BLEProperty::Notify,
                                BLEPermission::ReadAuthenticated);
  st = server.start();
  if (!st) {
    problem(PB_ERROR, "Bluetooth: failed to start the service (%s)", st.toString());
    return false;
  }
  BLEAdvertising adv = BLE.getAdvertising();
  adv.addServiceUUID(BLEUUID(BLE_SERVICE_UUID));
  adv.setScanResponse(true);  // the name goes in the scan response
  started = true;
  return true;
}

// Bring the stack in line with the settings.
static void applySettings() {
  bool on;
  uint32_t pk;
  {
    AppLock lock;
    on = S.bleOn;
    pk = S.blePasskey;
  }
  if (!started) {
    if (!on || !startStack(pk)) return;
    advertiseOn(true);
    appLog("Bluetooth: on as \"%s\"", name.c_str());
    return;
  }
  if (pk != passkeyNow) {
    BLE.getSecurity().setStaticPassKey(pk);
    BLE.getSecurity().deleteAllBonds();
    passkeyNow = pk;
    disconnectAll();
    appLog("Bluetooth: new passkey; phones must pair again");
  }
  if (!on) disconnectAll();
  advertiseOn(on);
}

static void handleEvent(const BleEvent &ev) {
  switch (ev.kind) {
    case EV_REQUEST:
    case EV_TOO_LONG: runRequest(ev); break;
    case EV_CONNECTED:
      appLog("Bluetooth: a phone connected");
      advertiseOn(true);  // room for another one
      break;
    case EV_DISCONNECTED: {
      AppLock lock;
      scriptsReleaseBy(BY);  // a held Run lets go
      appLog("Bluetooth: a phone disconnected");
      break;
    }
    case EV_PAIRED: appLog("Bluetooth: a phone paired"); break;
    case EV_PAIR_FAILED: problem(PB_WARN, "Bluetooth: pairing failed (wrong passkey?)"); break;
  }
}

static bool due(volatile uint32_t &at) {
  if (!at || (int32_t)(millis() - at) < 0) return false;
  at = 0;
  return true;
}

static void bleTask(void *) {
  applySettings();
  for (;;) {
    BleEvent ev;
    if (xQueueReceive(events, &ev, pdMS_TO_TICKS(100)) == pdTRUE) handleEvent(ev);
    if (due(applyAt)) applySettings();
    if (due(forgetAt) && started) {
      BLE.getSecurity().deleteAllBonds();
      disconnectAll();
      appLog("Bluetooth: every paired phone forgotten");
    }
  }
}

// ---- Interface -------------------------------------------------------------------------------------
void bleBegin() {
  events = xQueueCreate(8, sizeof(BleEvent));
  xTaskCreatePinnedToCore(bleTask, "ble", BLE_TASK_STACK, nullptr, 1, nullptr, ARDUINO_RUNNING_CORE);
}

// Later, so that a reply over Bluetooth goes out before the link changes.
void bleSettingsChanged() {
  applyAt = (millis() + 500) | 1;
}

void bleForgetAll() {
  forgetAt = (millis() + 500) | 1;
}

void bleJson(JsonObject o) {
  o["on"] = S.bleOn;
  o["running"] = started;
  if (!started) return;
  o["name"] = name;
  o["connected"] = server.getConnectedCount();
  o["paired"] = BLE.getSecurity().getBondedDevices().size();
}

String bleText() {
  if (!started) return S.bleOn ? "Bluetooth: starting\n" : "Bluetooth: off\n";
  return "Bluetooth \"" + name + "\": " + (S.bleOn ? "on" : "off") + ", " +
         server.getConnectedCount() + " connected, " +
         BLE.getSecurity().getBondedDevices().size() + " paired\n";
}
