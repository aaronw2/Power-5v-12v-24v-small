// BoostControl - enable the LM51261A boost and program it over I2C.
//
//   on / off          drive UVLO/EN
//   v <volts>         set VOUT by I2C (6..MAX_VOLTS)
//   track             VOUT from the ATRK resistor again (default)
//   status            state, flags, registers
//   clear             clear latched flags
//   dem / fpwm / pin  light-load mode: DEM = efficient, skips pulses, no
//                     reverse current; FPWM = fixed frequency, fastest
//                     response, can pull VOUT down (current back to VIN);
//                     pin = follow the MODE pin (FPWM on the Power board)
//   slew <0-7>        1 V per 100 us * 2^(n-1); 0 = immediate
//
// Settings are lost when EN goes low; enable() writes them back.
// A boost cannot go below its input: with VOUT set under VIN it enters
// BYPASS and VOUT follows VIN.
#include <Wire.h>
#include <LM51261A.h>

#if defined(ARDUINO_ESP32S3_POWER)
const int EN_PIN = GPIO_36V_EN;      // 45
const int NFAULT_PIN = GPIO_36V_OK;  // 41 (PG_36)
// The +36V rail on the Power board is designed for 36 V: check the
// capacitor, diode and load ratings before going higher.
const uint8_t MAX_VOLTS = 36;
#else
const int EN_PIN = -1;
const int NFAULT_PIN = -1;
const uint8_t MAX_VOLTS = 24;
#endif

LM51261A boost;

static void showStatus() {
  LM51261A::Registers r;
  if (!boost.readAll(r)) {
    Serial.println("no answer at 0x60 (EN low?)");
    return;
  }
  int v = boost.voltageSetting();
  Serial.printf("state %s, VOUT %s", LM51261A::stateName(r.state & 0xF),
                v > 0 ? (String(v) + " V (I2C)").c_str() : "ATRK pin");
  Serial.printf(", flags: %s, nFAULT %s\n",
                LM51261A::statusString(r.status).c_str(),
                boost.faultPinActive() ? "LOW" : "high");
  Serial.printf("  VOUT 0x%02X CFG1 0x%02X CFG2 0x%02X CFG3 0x%02X\n", r.vout,
                r.config1, r.config2, r.config3);
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Wire.begin();
  boost.begin(Wire, LM51261A::DEFAULT_ADDRESS, EN_PIN, NFAULT_PIN);
  Serial.println(
      "on | off | v volts | track | status | clear | dem | fpwm | pin |"
      " slew n");
}

void loop() {
  if (boost.faultPending()) {
    boost.clearFaultPending();
    if (boost.isEnabled()) {
      Serial.print("nFAULT went low: ");
      showStatus();
    }
  }
  if (!Serial.available()) return;
  String line = Serial.readStringUntil('\n');
  line.trim();
  String cmd = line, arg;
  int sp = line.indexOf(' ');
  if (sp > 0) {
    cmd = line.substring(0, sp);
    arg = line.substring(sp + 1);
  }
  bool ok = true;
  if (cmd == "on") {
    ok = boost.enable(true) && boost.waitRegulating(100);
    boost.enableFaultInterrupt();  // nFAULT is low while disabled
  } else if (cmd == "off") {
    boost.disableFaultInterrupt();
    ok = boost.enable(false);
  } else if (cmd == "v") {
    int v = arg.toInt();
    if (v < 6 || v > MAX_VOLTS) {
      Serial.printf("6..%u V\n", MAX_VOLTS);
      return;
    }
    ok = boost.setVoltage(v);
  } else if (cmd == "track") {
    ok = boost.useTrackingPin();
  } else if (cmd == "clear") {
    ok = boost.clearFaults();
  } else if (cmd == "dem" || cmd == "fpwm" || cmd == "pin") {
    ok = boost.setMode(cmd == "dem"    ? LM51261A::MODE_DEM
                       : cmd == "fpwm" ? LM51261A::MODE_FPWM
                                       : LM51261A::MODE_PIN);
  } else if (cmd == "slew") {
    ok = boost.setSlewRate((LM51261A::Slew)(arg.toInt() & 7));
  } else if (cmd != "status") {
    Serial.println("?");
    return;
  }
  Serial.println(ok ? "ok" : "FAILED");
  showStatus();
}
