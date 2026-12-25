// PowerBoardApp - menu on the USB Serial/JTAG port
#include "console.h"
#include "app.h"
#include "ble.h"
#include "config.h"
#include "firmware.h"
#include "problems.h"
#include "safety.h"
#include "script_lang.h"
#include "scripts.h"
#include "settings.h"
#include "web.h"
#include <functional>

#if ARDUINO_USB_MODE != 1
#error "Tools > USB Mode must be \"Hardware CDC and JTAG\": the menu uses the USB Serial/JTAG port"
#endif
#if ARDUINO_USB_CDC_ON_BOOT
#define CON Serial
#else
#define CON HWCDCSerial
#endif

enum Menu : uint8_t {
  M_MAIN, M_STATUS, M_OUT, M_RAIL, M_LIMIT, M_EYES, M_BLOWER, M_PD, M_WIFI,
  M_FAULT, M_SYSTEM
};
static const char *const MENU_NAMES[] = {
    "main", "status", "outputs", "rails", "limits", "eyes", "blower",
    "usb-pd", "wifi", "faults", "system"};

static Menu menu = M_MAIN;
static String line;
static bool lastCr;
static std::function<void(const String &)> asking;
static String askText;

// ---- Output --------------------------------------------------------------------------------
static void out(const String &s) {
  String t = s;
  t.replace("\r\n", "\n");
  t.replace("\n", "\r\n");  // for screen, PuTTY and friends
  CON.print(t);
}

static void prompt() {
  if (asking)
    out(askText);
  else
    out(String("\n") + MENU_NAMES[menu] + "> ");
  CON.print(line);
}

static void logLine(const char *text) {
  out(String("\r\x1b[K") + "[log] " + text + "\n");  // above the prompt
  prompt();
}

static void ask(const String &q, std::function<void(const String &)> fn) {
  asking = fn;
  askText = q + " ";
}

// Change settings through the same checks as the web page and API.
static void patch(JsonDocument &d) {
  String err;
  bool wifi;
  if (appApplyConfig(d.as<JsonVariantConst>(), err, wifi)) {
    out("ok\n");
    if (wifi) {
      out("Wi-Fi restarts with the new settings.\n");
      webRestartWifi();
    }
  } else {
    out("error: " + err + "\n");
  }
}

static String passkeyText() {
  char k[8];
  snprintf(k, sizeof k, "%06lu", (unsigned long)S.blePasskey);
  return k;
}

static void askClearProblems() {
  ask("Clear the problem log in flash? It can't be undone. (yes/no)", [](const String &s) {
    if (s != "yes") return out("not changed\n");
    problemsClear();
    out("problem log cleared\n");
  });
}

static void done(const String &e) {
  out(e.length() ? "error: " + e + "\n" : String("ok\n"));
}

static bool toNumber(const String &s, double &v) {
  if (!s.length()) return false;
  char *end;
  v = strtod(s.c_str(), &end);
  return *end == 0;
}

// Ask for a number and store it at d[a][b] (times scale).
static void askNum(const String &q, const char *a, const char *b,
                   double scale = 1) {
  ask(q, [=](const String &s) {
    double v;
    if (!toNumber(s, v)) return out("not changed\n");
    JsonDocument d;
    d[a][b] = v * scale;
    patch(d);
  });
}

static void askList(const String &q, const char *a, const char *b) {
  ask(q, [=](const String &s) {
    if (!s.length()) return out("not changed\n");
    JsonDocument d;
    JsonArray l = d[a][b].to<JsonArray>();
    String t = s + ",";
    int from = 0;
    for (int i = 0; i < (int)t.length(); i++)
      if (t[i] == ',' || t[i] == ' ') {
        String n = t.substring(from, i);
        n.trim();
        if (n.length()) l.add(n.toInt());
        from = i + 1;
      }
    patch(d);
  });
}

static String onOff(bool b) {
  return b ? "on" : "off";
}
static String degF(float c) {
  return String(c, 1) + " C (" + String(c * 9 / 5 + 32, 0) + " F)";
}

// ---- Menus -----------------------------------------------------------------------------------
static void showMenu() {
  switch (menu) {
    case M_MAIN:
      out("\nPower board " APP_VERSION " - type a number, or ? for commands\n"
          "  1 Status                 6 Case blower\n"
          "  2 Outputs (fans, motors) 7 USB-C power (PD)\n"
          "  3 Rails and voltages     8 Wi-Fi and Bluetooth\n"
          "  4 Limits                 9 Faults, safety and log\n"
          "  5 Eyes and LEDs          0 System and firmware\n"
          "  e Expressions (scripts started by the buttons on J205)\n");
      break;
    case M_STATUS:
      out("\n" + appStatusText());
      menu = M_MAIN;
      break;
    case M_OUT: {
      out("\nOutputs (* = on)\n");
      uint8_t on = appOutputsOn(), want = appOutputsWanted();
      for (int i = 0; i < OUTPUT_COUNT; i++)
        out(String("  ") + (i + 1) + (on >> i & 1 ? " * " : want >> i & 1 ? " ~ " : "   ") +
            "J" + (501 + i) + " " + S.outName[i] + (i < 4 ? "  (fan, 12 V)" : "  (motor, 36 V)") + "\n");
      out("  1-8 switch that output on/off\n"
          "  a fans on    s fans off    d motors on    f motors off\n"
          "  x everything off    n rename an output    b back\n");
      break;
    }
    case M_RAIL:
      out(String("\nRails\n") +
          "  1 5 V rail on/off   (now " + onOff(railIsOn(RAIL_5V)) + ")\n" +
          "  2 12 V rail on/off  (now " + onOff(railIsOn(RAIL_12V)) + ", set " +
          String(S.v12Mv / 1000.0, 2) + " V)\n" +
          "  3 36 V rail on/off  (now " + onOff(railIsOn(RAIL_36V)) + ", set " +
          (S.v36V ? String(S.v36V) + " V" : String("36 V by resistor")) + ")\n" +
          "  4 set the 12 V rail voltage (" + RAIL_12V_MIN_MV / 1000 + "-" +
          RAIL_12V_MAX_MV / 1000 + " V)\n" +
          "  5 set the 36 V rail voltage (" + RAIL_36V_MIN_V + "-" + RAIL_36V_MAX_V +
          " V, 0 = resistor)\n  b back\n");
      break;
    case M_LIMIT:
      out(String("\nLimits\n") +
          "  1 12 V current warning     " + S.i12WarnMa + " mA\n" +
          "  2 12 V current, rail off   " + S.i12CritMa + " mA (max " + I12_MAX_MA + ")\n" +
          "  3 5 V current warning      " + S.i5WarnMa + " mA\n" +
          "  4 5 V current, rail off    " + S.i5CritMa + " mA (max " + I5_MAX_MA + ")\n" +
          "  5 temperature warning      " + degF(S.tempWarnC) + "\n" +
          "  6 temperature, motors off  " + degF(S.tempCritC) + "\n" +
          "  7 temperature, all off     " + degF(S.tempShutdownC) + "\n" +
          "  8 36 V input warning       " + S.i36WarnMa + " mA\n" +
          "  9 36 V input, rail off     " + S.i36CritMa + " mA (max " + I36_MAX_MA +
          ")\n" +
          " 10 ESP32 chip warning       " + degF(S.chipWarnC) + "\n" +
          " 11 ESP32 chip, motors off   " + degF(S.chipCritC) + "\n  b back\n");
      break;
    case M_EYES: {
      String px, col;
      for (int i = 0; i < S.nEyeLeds; i++) {
        char c[8];
        snprintf(c, sizeof c, "#%06lX", (unsigned long)S.eyeColor[i]);
        px += String(i ? "," : "") + S.eyeLeds[i];
        col += String(i ? " " : "") + c;
      }
      String st;
      for (int i = 0; i < S.nStatusLeds; i++) st += String(i ? "," : "") + S.statusLeds[i];
      out(String("\nEyes and LEDs\n") +
          "  1 eyes on/off          (" + onOff(S.eyesOn) + ")\n" +
          "  2 eye brightness       (" + S.eyeBrightness + " %)\n" +
          "  3 colour of all eyes   (" + col + ")\n" +
          "  4 colour of one eye\n" +
          "  5 eye LED pixels       (" + px + ")\n" +
          "  6 status LED pixels    (" + st + ")\n" +
          "  7 status LED brightness (" + S.statusBrightness + " %)\n" +
          "  8 effect                (" + xs::fxName(S.eyeEffect) + ")\n" +
          "  9 effect speed 1-100    (" + S.eyeSpeed + ")\n" +
          "  r random colours, the same    R random colours, one for each eye\n" +
          "  a dim in low light      (" + onOff(S.lightOn) + "; " + appLightText() + ")\n" +
          "  d dimming: dark at " + S.lightDarkLux + " lx and below, eyes at " + S.lightDarkPct +
          " %; full from " + S.lightBrightLux + " lx\n" +
          "  l status LEDs dim too   (" + onOff(S.lightStatus) + ")\n" +
          "  Pixel 0 is D201 on the board; the eye chain on J203 starts at 1.\n"
          "  b back\n");
      break;
    }
    case M_BLOWER:
      out(String("\nCase blower\n") +
          "  1 automatic/manual     (" + (S.blowerAuto ? "automatic" : "manual") + ")\n" +
          "  2 manual speed         (" + S.blowerDutyPct + " %)\n" +
          "  3 off/start/full temperatures (" + String(S.blowerOffC, 0) + "/" +
          String(S.blowerStartC, 0) + "/" + String(S.blowerFullC, 0) + " C)\n" +
          "  4 slowest/fastest      (" + S.blowerMinPct + "/" + S.blowerMaxPct + " %)\n" +
          "  5 full speed when a motor starts (" + onOff(S.blowerBoost) + ")\n  b back\n");
      break;
    case M_PD:
      out("\n" + appPdText() +
          "  1 refresh    2 ask for another voltage    b back\n");
      break;
    case M_WIFI:
      out("\nWi-Fi and Bluetooth\n" + webText() + bleText() +
          "  1 access point name\n  2 access point password\n"
          "  3 also join a network (name and password)\n"
          "  4 firmware update password\n  5 show the passwords\n"
          "  6 restart Wi-Fi\n  7 Bluetooth on/off (" + onOff(S.bleOn) + ")\n"
          "  8 Bluetooth passkey\n  9 forget every paired phone\n  b back\n");
      break;
    case M_FAULT:
      out("\nFaults and warnings\n" + appFaultText() + safetyText() +
          "  1 clear faults    2 show the log    3 EMERGENCY STOP\n"
          "  4 problem log (kept in flash)    5 clear the problem log    b back\n");
      break;
    case M_SYSTEM:
      out("\nSystem and firmware\n" + fwText() +
          "Uptime " + String(millis() / 1000) + " s, free memory " +
          String(ESP.getFreeHeap()) + " bytes\n" +
          "  1 save the settings now   2 restart\n"
          "  3 confirm the running firmware   4 start the backup firmware\n"
          "  5 restore outputs at power-up (" + onOff(S.restoreOnBoot) + ")\n"
          "  6 status as JSON   7 settings as JSON\n"
          "  9 factory reset (all settings)   b back\n");
      break;
  }
}

static void printJson(void (*fill)(JsonDocument &)) {
  JsonDocument d;
  fill(d);
  String s;
  serializeJsonPretty(d, s);
  out(s + "\n");
}

// A menu choice. Returns false if the line isn't one.
static bool choose(const String &c) {
  if (c == "b" && menu != M_MAIN) {
    menu = M_MAIN;
    showMenu();
    return true;
  }
  if (menu == M_MAIN && (c == "e" || c == "E")) {
    out("\n" + scriptsText() +
        "  expr show|run|stop|delete <n>, expr edit <n|new>, expr button <n> <0-4>\n");
    return true;
  }
  if (menu == M_MAIN) {
    if (c.length() != 1 || !isDigit(c[0])) return false;
    static const Menu m[] = {M_SYSTEM, M_STATUS, M_OUT, M_RAIL, M_LIMIT, M_EYES,
                             M_BLOWER, M_PD, M_WIFI, M_FAULT};
    menu = m[c[0] - '0'];
    showMenu();
    return true;
  }
  if (menu == M_OUT) {
    int n = c.toInt();
    if (n >= 1 && n <= OUTPUT_COUNT && c == String(n)) {
      bool on = !(appOutputsWanted() >> (n - 1) & 1);
      done(appSetOutput(n - 1, on));
    } else if (c == "a") done(appSetGroup("fans", true));
    else if (c == "s") done(appSetGroup("fans", false));
    else if (c == "d") done(appSetGroup("motors", true));
    else if (c == "f") done(appSetGroup("motors", false));
    else if (c == "x") done(appAllOff());
    else if (c == "n")
      ask("Output number (1-8):", [](const String &s) {
        int i = s.toInt();
        if (i < 1 || i > OUTPUT_COUNT) return out("not changed\n");
        ask("New name (up to 19 characters):", [i](const String &name) {
          if (!name.length()) return out("not changed\n");
          JsonDocument d;
          JsonArray a = d["outputs"]["names"].to<JsonArray>();
          for (int k = 0; k < OUTPUT_COUNT; k++) a.add(k == i - 1 ? name.c_str() : S.outName[k]);
          patch(d);
        });
      });
    else return false;
    return true;
  }
  if (menu == M_RAIL) {
    if (c == "1") done(appSetRail(RAIL_5V, !railIsOn(RAIL_5V)));
    else if (c == "2") done(appSetRail(RAIL_12V, !railIsOn(RAIL_12V)));
    else if (c == "3") done(appSetRail(RAIL_36V, !railIsOn(RAIL_36V)));
    else if (c == "4")
      ask("12 V rail voltage in volts:", [](const String &s) {
        double v;
        if (toNumber(s, v)) done(appSet12Mv((uint32_t)(v * 1000 + 0.5)));
        else out("not changed\n");
      });
    else if (c == "5")
      ask("36 V rail voltage in volts (0 = resistor setting):", [](const String &s) {
        double v;
        if (toNumber(s, v)) done(appSet36V((int)v));
        else out("not changed\n");
      });
    else return false;
    return true;
  }
  if (menu == M_LIMIT) {
    static const char *const key[] = {"i12WarnMa", "i12CritMa", "i5WarnMa",   "i5CritMa",
                                      "tempWarnC", "tempCritC", "tempShutdownC",
                                      "i36WarnMa", "i36CritMa", "chipWarnC",
                                      "chipCritC"};
    int n = c.toInt();
    if (n < 1 || n > 11 || c != String(n)) return false;
    bool ma = n <= 4 || n == 8 || n == 9;
    askNum(ma ? "New value in mA:" : "New value in degrees C:", "limits", key[n - 1]);
    return true;
  }
  if (menu == M_EYES) {
    if (c == "1") {
      JsonDocument d;
      d["on"] = !S.eyesOn;
      String e;
      appApplyEyes(d.as<JsonVariantConst>(), e);
      done(e);
    } else if (c == "2") askNum("Brightness 0-100 %:", "eyes", "brightness");
    else if (c == "8")
      ask("Effect (steady, throb, blink, rainbow, flicker, fire):", [](const String &s) {
        JsonDocument d;
        d["effect"] = s;
        String e;
        appApplyEyes(d.as<JsonVariantConst>(), e);
        done(e);
      });
    else if (c == "9") askNum("Speed 1 (slow) - 100 (fast):", "eyes", "speed");
    else if (c == "r" || c == "R") {
      JsonDocument d;
      d["random"] = c == "R" ? "each" : "same";
      String e;
      appApplyEyes(d.as<JsonVariantConst>(), e);
      done(e);
    }
    else if (c == "3")
      ask("Colour as #rrggbb (e.g. #00a0ff):", [](const String &s) {
        JsonDocument d;
        d["color"] = s.startsWith("#") ? s : "#" + s;
        String e;
        appApplyEyes(d.as<JsonVariantConst>(), e);
        done(e);
      });
    else if (c == "4")
      ask("Eye number (1, 2, ...):", [](const String &s) {
        int i = s.toInt();
        if (i < 1 || i > S.nEyeLeds) return out("no such eye\n");
        ask("Colour as #rrggbb:", [i](const String &col) {
          JsonDocument d;
          JsonArray a = d["colors"].to<JsonArray>();
          for (int k = 0; k < S.nEyeLeds; k++) {
            char b[8];
            snprintf(b, sizeof b, "#%06lX", (unsigned long)S.eyeColor[k]);
            a.add(k == i - 1 ? (col.startsWith("#") ? col : "#" + col) : String(b));
          }
          String e;
          appApplyEyes(d.as<JsonVariantConst>(), e);
          done(e);
        });
      });
    else if (c == "5") askList("Eye pixels, e.g. 1,2 (or 2,3 with a second status LED):", "leds", "eyes");
    else if (c == "6") askList("Status LED pixels, e.g. 0 or 0,1:", "leds", "status");
    else if (c == "7") askNum("Status LED brightness 0-100 %:", "leds", "statusBrightness");
    else if (c == "a" || c == "l") {
      JsonDocument d;
      if (c == "a") d["ambient"]["on"] = !S.lightOn;
      else d["ambient"]["statusLeds"] = !S.lightStatus;
      patch(d);
    } else if (c == "d")
      ask("Dark at or below (lx), full light from (lx), eye light in the dark (%), e.g. 5 200 25:",
          [](const String &s) {
            int dark, bright, pct;
            if (sscanf(s.c_str(), "%d %d %d", &dark, &bright, &pct) != 3) return out("not changed\n");
            JsonDocument d;
            d["ambient"]["darkLux"] = dark;
            d["ambient"]["brightLux"] = bright;
            d["ambient"]["darkPct"] = pct;
            patch(d);
          });
    else return false;
    return true;
  }
  if (menu == M_BLOWER) {
    if (c == "1") {
      JsonDocument d;
      d["blower"]["auto"] = !S.blowerAuto;
      patch(d);
    } else if (c == "2") askNum("Manual speed 0-100 %:", "blower", "dutyPct");
    else if (c == "3") {
      ask("Off below, start at, full at (C), e.g. 35 40 55:", [](const String &s) {
        float a, b, f;
        if (sscanf(s.c_str(), "%f %f %f", &a, &b, &f) != 3) return out("not changed\n");
        JsonDocument d;
        d["blower"]["offC"] = a;
        d["blower"]["startC"] = b;
        d["blower"]["fullC"] = f;
        patch(d);
      });
    } else if (c == "4")
      ask("Slowest and fastest %, e.g. 25 100:", [](const String &s) {
        int a, b;
        if (sscanf(s.c_str(), "%d %d", &a, &b) != 2) return out("not changed\n");
        JsonDocument d;
        d["blower"]["minPct"] = a;
        d["blower"]["maxPct"] = b;
        patch(d);
      });
    else if (c == "5") {
      JsonDocument d;
      d["blower"]["boostWithMotors"] = !S.blowerBoost;
      patch(d);
    } else return false;
    return true;
  }
  if (menu == M_PD) {
    if (c == "1") showMenu();
    else if (c == "2")
      ask("Voltage: 5, 9, 12, 15 or 20 (0 = back to the SW101 setting):", [](const String &s) {
        int v = s.toInt();
        if (!s.length()) return out("not changed\n");
        ask("Keep it after a restart? (y/n)", [v](const String &k) {
          out("Every output goes off for a few seconds...\n");
          done(appPdRequest(v * 1000, k.startsWith("y")));
        });
      });
    else return false;
    return true;
  }
  if (menu == M_WIFI) {
    if (c == "1")
      ask("Access point name (empty = the default " + defaultApSsid() + "):", [](const String &s) {
        JsonDocument d;
        d["wifi"]["apSsid"] = s;
        patch(d);
      });
    else if (c == "2")
      ask("Access point password (8-63 characters):", [](const String &s) {
        if (!s.length()) return out("not changed\n");
        JsonDocument d;
        d["wifi"]["apPassword"] = s;
        patch(d);
      });
    else if (c == "3")
      ask("Network name (empty = don't join any):", [](const String &ssid) {
        if (!ssid.length()) {
          JsonDocument d;
          d["wifi"]["staSsid"] = "";
          return patch(d);
        }
        ask("Its password (empty for an open network):", [ssid](const String &p) {
          JsonDocument d;
          d["wifi"]["staSsid"] = ssid;
          d["wifi"]["staPassword"] = p;
          patch(d);
        });
      });
    else if (c == "4")
      ask("Firmware update password (8 or more characters):", [](const String &s) {
        if (!s.length()) return out("not changed\n");
        JsonDocument d;
        d["wifi"]["otaPassword"] = s;
        patch(d);
      });
    else if (c == "5")
      out(String("Access point \"") + apSsid() + "\" password: " + S.apPass +
          "\nUpdate login: " OTA_USER " / " + S.otaPass +
          (S.staSsid[0] ? String("\nNetwork \"") + S.staSsid + "\" password: " + S.staPass : String("")) +
          "\nBluetooth passkey: " + passkeyText() + "\n");
    else if (c == "6") {
      webRestartWifi();
      out("ok\n");
    } else if (c == "7") {
      JsonDocument d;
      d["ble"]["on"] = !S.bleOn;
      patch(d);
    } else if (c == "8")
      ask("Bluetooth passkey (6 digits; paired phones must pair again):", [](const String &s) {
        if (!s.length()) return out("not changed\n");
        JsonDocument d;
        d["ble"]["passkey"] = s;
        patch(d);
      });
    else if (c == "9") {
      bleForgetAll();
      out("ok\n");
    } else return false;
    return true;
  }
  if (menu == M_FAULT) {
    if (c == "1") {
      appClearFaults();
      out("faults cleared\n" + appFaultText());
    } else if (c == "2") out(appLogText(30));
    else if (c == "3") {
      appEmergencyStop();
      out("EMERGENCY STOP: everything off. Clear faults (1) to use it again.\n");
    } else if (c == "4") out(problemsText());
    else if (c == "5") askClearProblems();
    else return false;
    return true;
  }
  if (menu == M_SYSTEM) {
    if (c == "1") {
      settingsSaveNow();
      out("saved\n");
    } else if (c == "2") {
      out("restarting...\n");
      fwRestartSoon(300);
    } else if (c == "3") done(fwConfirm());
    else if (c == "4")
      ask("Start the backup firmware now? (yes/no)", [](const String &s) {
        if (s == "yes") done(fwBootBackup());
        else out("not changed\n");
      });
    else if (c == "5") {
      JsonDocument d;
      d["outputs"]["restoreOnBoot"] = !S.restoreOnBoot;
      patch(d);
    } else if (c == "6") printJson(appStatusJson);
    else if (c == "7") printJson(appConfigJson);
    else if (c == "9")
      ask("Type \"factory\" to erase every setting (Wi-Fi too):", [](const String &s) {
        if (s != "factory") return out("not changed\n");
        settingsFactoryReset();
        out("settings erased; restarting\n");
        fwRestartSoon(300);
      });
    else return false;
    return true;
  }
  return false;
}

// ---- Expressions ------------------------------------------------------------------------------
static String editText;

// One line of the script at a time, until a line with only "."
static void collectScript(int id, const String &name) {
  ask("|", [id, name](const String &l) {
    if (l == ".") {
      int saved = id;
      String e = scriptSave(saved, name, scriptButton(id), editText);
      out(e.length() ? "error: " + e + "\nnot saved\n"
                     : "saved as expression " + String(saved) + "\n");
      return;
    }
    if (editText.length() + l.length() + 1 > SCRIPT_TEXT_MAX)
      return out("too long: not saved\n");
    editText += l + "\n";
    collectScript(id, name);
  });
}

static void editScript(int id) {  // 0 = new
  String old = scriptName(id);
  ask(id ? "Name (Enter = \"" + old + "\"):" : String("Name:"), [id, old](const String &n) {
    String name = n.length() ? n : old;
    if (!name.length()) return out("cancelled\n");
    editText = "";
    out("Type or paste the script (the old one is replaced). A line with only . ends\n"
        "it; Ctrl-C cancels.\n");
    collectScript(id, name);
  });
}

static void exprCommand(String b, const String &c) {
  b.toLowerCase();
  int n = c.toInt();
  if (!b.length() || b == "list") {
    out(scriptsText());
  } else if (b == "show") {
    if (scriptExists(n)) out(scriptText(n));
    else out("no expression " + c + "\n");
  } else if (b == "run") {
    done(scriptRun(n, false, "console"));
  } else if (b == "stop") {
    done(scriptStop(c.length() ? n : 0));
  } else if (b == "delete") {
    done(scriptDelete(n));
  } else if (b == "edit") {
    if (c == "new") editScript(0);
    else if (scriptExists(n)) editScript(n);
    else out("expr edit <n>, or expr edit new\n");
  } else if (b == "button") {
    int sp = c.indexOf(' ');
    if (sp < 0 || !scriptExists(n)) return out("expr button <n> <0-" + String(BUTTON_COUNT) + ">\n");
    int id = n;
    done(scriptSave(id, scriptName(n), c.substring(sp + 1).toInt(), scriptText(n)));
  } else {
    out("expr [list|show|run|stop|edit|button|delete]\n");
  }
}

// ---- Commands (any menu) ---------------------------------------------------------------------
static void help() {
  out("\nCommands (any menu):\n"
      "  m                   main menu        s, status     status\n"
      "  out <1-8> on|off    one output       fans on|off   motors on|off\n"
      "  alloff              everything off   estop         emergency stop\n"
      "  rail <5|12|36> on|off                v12 <volts>   v36 <volts, 0=resistor>\n"
      "  eyes on|off         eyes #rrggbb     eyes bright <0-100>\n"
      "  eyes effect <steady|throb|blink|rainbow|flicker|fire>   eyes speed <1-100>\n"
      "  eyes random [each]  new random colours, the same or one for each eye\n"
      "  eyes auto on|off    dim the eyes in low light (light sensor on J202)\n"
      "  expr                expressions (button scripts) and the J205 buttons\n"
      "  expr show|run|stop|delete <n>      expr stop = stop all\n"
      "  expr edit <n|new>   type or paste a script; a line with only . ends it\n"
      "  expr button <n> <0-4>              the button that starts it (0 = none)\n"
      "  ap name <name>      ap pass <password>   (Wi-Fi access point)\n"
      "  ble on|off          ble passkey <6 digits>    ble forget (paired phones)\n"
      "  clear               clear faults     log           event log\n"
      "  problems            problem log (kept in flash)    problems clear\n"
      "  pd <0|5|9|12|15|20> ask the charger for a voltage (0 = SW101)\n"
      "  fw                  firmware slots   confirm       confirm firmware\n"
      "  json status|config|info|log|firmware    show as JSON\n"
      "  json {...}          change settings (same JSON as POST /api/v1/config)\n"
      "  save                save settings    reboot        restart\n");
}

static bool command(const String &l) {
  String a, b, c;
  int s1 = l.indexOf(' ');
  a = s1 < 0 ? l : l.substring(0, s1);
  String rest = s1 < 0 ? "" : l.substring(s1 + 1);
  rest.trim();
  int s2 = rest.indexOf(' ');
  b = s2 < 0 ? rest : rest.substring(0, s2);
  c = s2 < 0 ? "" : rest.substring(s2 + 1);
  c.trim();
  a.toLowerCase();

  if (a == "?" || a == "help") help();
  else if (a == "m" || a == "menu") {
    menu = M_MAIN;
    showMenu();
  } else if (a == "s" || a == "status") out(appStatusText());
  else if (a == "out" && b.toInt() >= 1 && (c == "on" || c == "off"))
    done(appSetOutput(b.toInt() - 1, c == "on"));
  else if ((a == "fans" || a == "motors") && (b == "on" || b == "off"))
    done(appSetGroup(a, b == "on"));
  else if (a == "alloff") done(appAllOff());
  else if (a == "expr" || a == "expressions") exprCommand(b, c);
  else if (a == "estop") {
    appEmergencyStop();
    out("EMERGENCY STOP: everything off until faults are cleared\n");
  } else if (a == "rail" && (c == "on" || c == "off")) {
    Rail r = b == "5" ? RAIL_5V : b == "12" ? RAIL_12V : b == "36" ? RAIL_36V : RAIL_COUNT;
    if (r == RAIL_COUNT) out("rail 5, 12 or 36\n");
    else done(appSetRail(r, c == "on"));
  } else if (a == "v12" && b.length()) done(appSet12Mv((uint32_t)(b.toFloat() * 1000 + 0.5)));
  else if (a == "v36" && b.length()) done(appSet36V(b.toInt()));
  else if (a == "eyes" && b == "auto" && (c == "on" || c == "off")) {
    JsonDocument d;
    d["ambient"]["on"] = c == "on";
    patch(d);
  } else if (a == "eyes" && b.length()) {
    JsonDocument d;
    if (b == "on" || b == "off") d["on"] = b == "on";
    else if (b == "bright") d["brightness"] = c.toInt();
    else if (b == "effect") d["effect"] = c;
    else if (b == "speed") d["speed"] = c.toInt();
    else if (b == "random") d["random"] = c == "each" ? "each" : "same";
    else d["color"] = b.startsWith("#") ? b : "#" + b;
    String e;
    appApplyEyes(d.as<JsonVariantConst>(), e);
    done(e);
  } else if (a == "ap" && b == "name") {
    JsonDocument d;
    d["wifi"]["apSsid"] = c;
    patch(d);
  } else if (a == "ap" && b == "pass" && c.length()) {
    JsonDocument d;
    d["wifi"]["apPassword"] = c;
    patch(d);
  } else if (a == "ble" && (b == "on" || b == "off")) {
    JsonDocument d;
    d["ble"]["on"] = b == "on";
    patch(d);
  } else if (a == "ble" && b == "passkey" && c.length()) {
    JsonDocument d;
    d["ble"]["passkey"] = c;
    patch(d);
  } else if (a == "ble" && b == "forget") {
    bleForgetAll();
    out("ok\n");
  } else if (a == "clear") {
    appClearFaults();
    out("faults cleared\n");
  } else if (a == "log") out(appLogText(30));
  else if (a == "problems" && b == "clear") askClearProblems();
  else if (a == "problems") out(problemsText());
  else if (a == "pd" && b.length()) done(appPdRequest(b.toInt() * 1000, false));
  else if (a == "fw") out(fwText());
  else if (a == "confirm") done(fwConfirm());
  else if (a == "json" && rest.startsWith("{")) {
    JsonDocument d;
    DeserializationError e = deserializeJson(d, rest);
    if (e) out(String("bad JSON: ") + e.c_str() + "\n");
    else patch(d);
  } else if (a == "json") {
    if (b == "status") printJson(appStatusJson);
    else if (b == "config") printJson(appConfigJson);
    else if (b == "info") printJson(appInfoJson);
    else if (b == "log") printJson(appLogJson);
    else if (b == "firmware") {
      JsonDocument d;
      fwJson(d.to<JsonObject>());
      String s;
      serializeJsonPretty(d, s);
      out(s + "\n");
    } else out("json status|config|info|log|firmware, or json {...}\n");
  } else if (a == "save") {
    settingsSaveNow();
    out("saved\n");
  } else if (a == "reboot" || a == "restart") {
    out("restarting...\n");
    fwRestartSoon(300);
  } else return false;
  return true;
}

static void handleLine(String l) {
  l.trim();
  if (asking) {
    auto fn = asking;
    asking = nullptr;
    fn(l);
  } else if (!l.length()) {
    showMenu();
  } else if (!choose(l) && !command(l)) {
    out("? unknown - type ? for the commands, m for the menu\n");
  }
}

// ---- Setup and loop -------------------------------------------------------------------------
void consoleBegin() {
  CON.setTxBufferSize(4096);
  CON.setTxTimeoutMs(20);  // don't stall the program if nobody listens
  CON.begin(115200);
}

void consoleBanner() {
  appSetLogSink(logLine);
  out("\n" APP_NAME " " APP_VERSION " - press Enter for the menu\n");
  out(webText());
  prompt();
}

void consoleLoop() {
  while (CON.available()) {
    int ch = CON.read();
    if (ch == '\r' || ch == '\n') {
      if (ch == '\n' && lastCr) {
        lastCr = false;
        continue;
      }
      lastCr = ch == '\r';
      out("\n");
      String l = line;
      line = "";
      handleLine(l);
      prompt();
    } else if (ch == 8 || ch == 127) {
      lastCr = false;
      if (line.length()) {
        line.remove(line.length() - 1);
        CON.print("\b \b");
      }
    } else if (ch == 3) {  // Ctrl-C: cancel a question
      lastCr = false;
      asking = nullptr;
      line = "";
      out("^C\n");
      prompt();
    } else if (ch >= 32 && ch < 127 && line.length() < 200) {
      lastCr = false;
      line += (char)ch;
      CON.write((uint8_t)ch);
    }
  }
}
