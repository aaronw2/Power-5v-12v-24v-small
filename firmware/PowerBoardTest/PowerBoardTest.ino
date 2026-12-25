// PowerBoardTest - production / bring-up test firmware for the
// Power-5v-12v-24v-small board
//
// Board: Tools > Board > esp32 > "ESP32S3 Power Small 5V/12V/36V"
// (esp32:esp32:esp32s3-power-small)
//        Partition scheme must have two OTA slots (default "16M Flash (3MB
//        APP/9.9MB FATFS)" does).
//
// Start a test run with:  BOOT button (hold 1 s) | serial console "all" | web
// page "Run all". LED: each test has its own colour, red = a test failed, green
// = everything passed. See ../../test/TEST_PLAN.md for the full procedure.

#include "config.h"
#include "hw.h"
#include "power.h"
#include "tests.h"
#include "web.h"

static void printHelp() {
  Serial.println(
      F("\nCommands:\n"
        "  all               run every test (stops at the first failure)\n"
        "  all -c            run every test, continue after failures\n"
        "  quick             run all tests except the interactive button test\n"
        "  test <id|n>       run one test\n"
        "  list              list tests and last results\n"
        "  rail <5|12|36> <on|off>\n"
        "  12v               12V setting, 12V/5V currents and faults\n"
        "  12v v <6-12>      set the 12V rail (fan speed; J301 too)\n"
        "  out <1-8> <on|off>  switch motor output J501..J508 (12V rail must "
        "be on)\n"
        "  outs <hex>        set all 8 motor outputs at once (bit0 = J501)\n"
        "  drv               read DRV81646 state/fault bits\n"
        "  pd                USB-PD contract and source PDOs seen\n"
        "  pd caps           ask the source for its PDOs (VBUS may blink)\n"
        "  pd v <5|9|12|15|20>  ask for this voltage (turns 12V/36V off)\n"
        "  pd default        back to the SW101 setting (turns 12V/36V off)\n"
        "  boost             LM51261A state, status and registers\n"
        "  boost v <6-36>    set 36V-rail VOUT by I2C (kept until reboot)\n"
        "  boost track       VOUT from the ATRK resistor again\n"
        "  boost dem|fpwm|pin  light-load mode (pin = FPWM on this board)\n"
        "  boost clear       clear latched LM51261A flags\n"
        "  led <rrggbb>      set the status LED colour\n"
        "  j204 <2-5> <0|1>  drive a J204 5V output\n"
        "  status            rails, PD contract, temperature, buttons\n"
        "  scan              I2C bus scan\n"
        "  off               everything off (5V stays on)\n"
        "  wifi <ssid> <pw>  save Wi-Fi credentials and reboot\n"
        "  wifi clear        forget Wi-Fi credentials (access point mode)\n"
        "  net               show network / OTA address\n"
        "  reboot"));
}

static void listTests() {
  static const char *st[] = {"-", "RUNNING", "PASS", "FAIL", "SKIPPED"};
  for (int i = 0; i < TEST_COUNT; i++)
    Serial.printf("%2d %-8s %-32s %-8s %s\n", i + 1, TESTS[i].id, TESTS[i].name,
                  st[results[i].state], results[i].msg.c_str());
}

static void pdCommand(const String &a1, const String &a2) {
  if (a1 == "v" || a1 == "default") {
    int v = a1 == "v" ? a2.toInt() : 0;
    if (a1 == "v" && v != 5 && v != 9 && v != 12 && v != 15 && v != 20) {
      Serial.println("pd v <5|9|12|15|20>");
      return;
    }
    String msg;
    pdRequestVoltage(v * 1000, msg);
    Serial.println(msg);
    Serial.println("12V and 36V rails are off: turn them on with \"rail\"");
    return;
  }
  if (a1.length() && a1 != "caps") {
    Serial.println("pd [caps | v <5|9|12|15|20> | default]");
    return;
  }
  if (!pdStart()) {
    Serial.println("CYPD3177 not answering");
    return;
  }
  Contract c;
  Pdo caps[CYPD3177::MAX_PDOS];
  int n;
  {
    I2CGuard g;
    pd.contract(c);
    n = a1 == "caps" ? pd.sourceCapabilities(caps, CYPD3177::MAX_PDOS)
                     : pd.cachedSourceCapabilities(caps, CYPD3177::MAX_PDOS);
  }
  Serial.printf("VBUS %.2f V, %s, VBUS switch %s\n", c.vbusMv / 1000.0f,
                !c.attached ? "no source"
                : c.pd      ? "PD contract"
                            : "Type-C",
                pdSwitchOn() ? "on" : "off");
  if (c.pd)
    Serial.printf("contract: %s, RDO position %u, %u mA\n",
                  c.pdo.toString().c_str(), c.rdo.position,
                  (unsigned)c.rdo.opMa);
  if (!n) {
    Serial.println(a1 == "caps" ? "no source capabilities received"
                                : "no source PDOs seen since boot "
                                  "(\"pd caps\" asks for them)");
    return;
  }
  for (int i = 0; i < n; i++)
    Serial.printf("  PDO %d: %s\n", i + 1, caps[i].toString().c_str());
  Serial.printf(
      "max %.1f V, %.2f A, %.0f W\n", pd.maxSourceVoltageMv() / 1000.0f,
      pd.maxSourceCurrentMa() / 1000.0f, pd.maxSourcePowerMw() / 1000.0f);
}

static void boostCommand(const String &a1, const String &a2) {
  if (!boost.isEnabled()) {
    Serial.println(
        "36V rail is off (rail 36 on): the LM51261A only answers "
        "while EN is high");
    return;
  }
  I2CGuard g;
  bool ok = true;
  if (a1 == "v") {
    int v = a2.toInt();
    if (v < 6 || v > BOOST_MAX_VOLTS) {
      Serial.printf("boost v <6-%d>\n", BOOST_MAX_VOLTS);
      return;
    }
    ok = boost.setVoltage(v);
  } else if (a1 == "track") {
    ok = boost.useTrackingPin();
  } else if (a1 == "dem" || a1 == "fpwm" || a1 == "pin") {
    ok = boost.setMode(a1 == "dem"    ? LM51261A::MODE_DEM
                       : a1 == "fpwm" ? LM51261A::MODE_FPWM
                                      : LM51261A::MODE_PIN);
  } else if (a1 == "clear") {
    ok = boost.clearFaults();
  } else if (a1.length()) {
    Serial.println("boost [v <volts> | track | dem | fpwm | pin | clear]");
    return;
  }
  if (!ok) Serial.println("I2C write failed");
  LM51261A::Registers r;
  if (!boost.readAll(r)) {
    Serial.println("LM51261A not answering at 0x60");
    return;
  }
  int v = boost.voltageSetting();
  Serial.printf("state %s, status %s, VOUT %s\n", LM51261A::stateName(r.state),
                LM51261A::statusString(r.status).c_str(),
                v > 0 ? (String(v) + " V (I2C)").c_str() : "ATRK pin");
  Serial.printf("VOUT 0x%02X CONFIG1 0x%02X CONFIG2 0x%02X CONFIG3 0x%02X\n",
                r.vout, r.config1, r.config2, r.config3);
}

static void buckCommand(const String &a1, const String &a2) {
  if (a1 == "v") {
    if (!buckSetMv(lroundf(a2.toFloat() * 1000))) {
      Serial.printf("12v v <%d-%d>, or no answer from the TPS55289\n",
                    RAIL_12V_MIN_MV / 1000, RAIL_12V_MAX_MV / 1000);
      return;
    }
    delay(100);
  } else if (a1.length()) {
    Serial.println("12v [v <volts>]");
    return;
  }
  Serial.printf("12V rail %s, set to %.2f V\n",
                buckRunning() ? "on" : "off", buckMv() / 1000.0f);
  Serial.printf("12V: %s   5V: %s   36V input: %s\n", monText(MON_12V).c_str(),
                monText(MON_5V).c_str(), monText(MON_36IN).c_str());
  String f = powerFaults();
  Serial.printf("faults since last read: %s\n",
                f.length() ? f.c_str() : "none");
}

static void printStatus() {
  for (int r = 0; r < RAIL_COUNT; r++)
    Serial.printf("%-4s rail: %s, PG %s\n", RAILS[r].name,
                  railEnabled((Rail)r) ? "on " : "off",
                  railGood((Rail)r) ? "good" : "low");
  Serial.printf("12V: %s   5V: %s   36V input: %s\n", monText(MON_12V).c_str(),
                monText(MON_5V).c_str(), monText(MON_36IN).c_str());
  Contract c;
  bool ok;
  {
    I2CGuard g;
    ok = pdStart() && pd.contract(c);
  }
  if (ok)
    Serial.printf(
        "USB-PD: VBUS %.1f V, contract %.1f V / %.2f A%s, VBUS switch %s\n",
        c.vbusMv / 1000.0f, c.mv / 1000.0f, c.ma / 1000.0f,
        c.pd ? "" : " (Type-C only)", pdSwitchOn() ? "on" : "off");
  else
    Serial.println("USB-PD: CYPD3177 not answering");
  float t;
  if (tmp102Read(t)) Serial.printf("Temperature: %.2f C\n", t);
  if (chipTempRead(t)) Serial.printf("ESP32 chip: %.1f C\n", t);
  Serial.printf("Motor outputs: 0x%02X, ~PWR_SW_FAULT %s (%u interrupts)\n",
                (unsigned)drv.commanded(),
                drv.faultPinActive() ? "ACTIVE" : "inactive",
                (unsigned)drv.faultCount());
  Serial.printf("Buttons J205-2..5: %d %d %d %d, BOOT %d\n", buttonDown(0),
                buttonDown(1), buttonDown(2), buttonDown(3), bootDown());
  Serial.printf("LED: %06X\n", (unsigned)ledGet());
}

static bool needIdle() {
  if (testsBusy()) {
    Serial.println("a test is running");
    return false;
  }
  return true;
}

static void command(String line) {
  line.trim();
  if (!line.length()) return;
  int sp = line.indexOf(' ');
  String cmd = sp < 0 ? line : line.substring(0, sp);
  String args = sp < 0 ? "" : line.substring(sp + 1);
  args.trim();
  String a1 = args, a2;
  sp = args.indexOf(' ');
  if (sp >= 0) {
    a1 = args.substring(0, sp);
    a2 = args.substring(sp + 1);
    a2.trim();
  }
  cmd.toLowerCase();

  if (cmd == "help" || cmd == "?")
    printHelp();
  else if (cmd == "all") {
    if (!testsStart(-1, true, a1 != "-c")) Serial.println("busy");
  } else if (cmd == "quick") {
    if (!testsStart(-1, false, true)) Serial.println("busy");
  } else if (cmd == "test") {
    int i = testsFindId(a1);
    if (i < 0)
      Serial.println("unknown test - see 'list'");
    else if (!testsStart(i, true, true))
      Serial.println("busy");
  } else if (cmd == "list")
    listTests();
  else if (cmd == "status")
    printStatus();
  else if (cmd == "net")
    Serial.println(netDescription());
  else if (cmd == "reboot")
    ESP.restart();
  else if (cmd == "scan") {
    uint8_t f[16];
    int n = i2cScan(f, 16);
    for (int i = 0; i < n; i++) Serial.printf("0x%02X ", f[i]);
    Serial.println(n ? "" : "nothing found");
  } else if (cmd == "wifi") {
    if (a1 == "clear")
      netSaveCredentials("", "");
    else if (a1.length())
      netSaveCredentials(a1, a2);
    else {
      Serial.println("wifi <ssid> <password> | wifi clear");
      return;
    }
    Serial.println("saved, rebooting");
    delay(200);
    ESP.restart();
  } else if (!needIdle())
    return;
  else if (cmd == "rail") {
    bool on = a2 == "on" || a2 == "1";
    int r = a1 == "5"    ? RAIL_5V
            : a1 == "12" ? RAIL_12V
            : a1 == "36" ? RAIL_36V
                         : -1;
    if (r < 0) {
      Serial.println("rail <5|12|36> <on|off>");
      return;
    }
    if (!on && r != RAIL_5V && driversPowered()) drv.allOff();
    railSet((Rail)r, on);
    delay(r == RAIL_36V ? 300 : 100);
    Serial.printf("%s rail %s, PG %s\n", RAILS[r].name, on ? "on" : "off",
                  railGood((Rail)r) ? "good" : "low");
  } else if (cmd == "out" || cmd == "outs") {
    if (!driversPowered()) {
      Serial.println("turn on the 12V rail first: +12V (VM1) powers U501, "
                     "which passes the frames to U502");
      return;
    }
    uint8_t o = drv.commanded();
    if (cmd == "outs")
      o = strtoul(a1.c_str(), nullptr, 16);
    else {
      int ch = a1.toInt();
      if (ch < 1 || ch > 8) {
        Serial.println("out <1-8> <on|off>");
        return;
      }
      o = (a2 == "on" || a2 == "1") ? (o | 1 << (ch - 1))
                                    : (o & ~(1 << (ch - 1)));
    }
    DRV81646::Status st;
    drv.write(o, &st);
    Serial.printf("commanded 0x%02X, state 0x%02X, fault 0x%02X%s\n", o,
                  (unsigned)st.state, (unsigned)st.fault,
                  st.spiStat ? "" : ", SPISTAT error");
  } else if (cmd == "drv") {
    if (!driversPowered()) {
      Serial.println("+12V is off: the drivers have no supply (rail 12 on)");
      return;
    }
    DRV81646::Status st;
    drv.read(st);
    Serial.printf(
        "U501 0x%02X U502 0x%02X  state 0x%02X fault 0x%02X SPISTAT %d nFAULT "
        "%s%s\n",
        st.raw[0], st.raw[1], (unsigned)st.state, (unsigned)st.fault,
        st.spiStat, drv.faultPinActive() ? "LOW" : "high",
        st.noResponse ? " (no response: VM off?)" : "");
  } else if (cmd == "pd") {
    pdCommand(a1, a2);
  } else if (cmd == "12v") {
    buckCommand(a1, a2);
  } else if (cmd == "boost") {
    boostCommand(a1, a2);
  } else if (cmd == "led")
    ledSet(strtoul(a1.c_str(), nullptr, 16));
  else if (cmd == "j204") {
    int p = a1.toInt();
    if (p < 2 || p > 5) {
      Serial.println("j204 <2-5> <0|1>");
      return;
    }
    j204Write(p - 2, a2 == "1" || a2 == "on");
  } else if (cmd == "off") {
    safeState();
    ledSet(LED_IDLE);
  } else
    Serial.println("unknown command - type 'help'");
}

void setup() {
  hwBegin();  // rails to a safe state first
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 1500) delay(10);
  logf("%s %s (%s %s)", FW_NAME, FW_VERSION, __DATE__, __TIME__);
  netBegin();
  ledSet(LED_IDLE);
  printHelp();
  Serial.print("> ");
}

void loop() {
  netLoop();
  pdPoll();  // log USB-PD events (attach, contract, OVP, ...)

  static String line;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r' || c == '\n') {
      if (line.length()) {
        Serial.println();
        command(line);
        Serial.print("> ");
      }
      line = "";
    } else if (c == 8 || c == 127) {
      if (line.length()) line.remove(line.length() - 1);
    } else {
      line += c;
      Serial.print(c);
    }
  }

  // Hold BOOT for 1 s to start a full run (when idle).
  static uint32_t bootSince = 0;
  if (!testsBusy() && bootDown()) {
    if (!bootSince)
      bootSince = millis();
    else if (millis() - bootSince > 1000) {
      testsStart(-1, true, true);
      bootSince = 0;
      while (bootDown()) delay(10);
    }
  } else
    bootSince = 0;

  delay(2);
}
