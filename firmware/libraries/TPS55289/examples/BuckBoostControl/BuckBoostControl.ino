// BuckBoostControl - run the TPS55289 buck-boost converter over I2C.
//
//   on / off       converter on (with the voltage and limit below) or off
//   v <volts>      output voltage, MIN_MV..MAX_MV
//   i <amps>       output current limit
//   pfm / fpwm     light-load mode: PFM saves power, FPWM has a fixed
//                  frequency and less ripple
//   status         settings and fault flags (reading clears the flags)
//
// The chip forgets its settings when EN goes low. enable() writes them back,
// but the output stays off until output(true).
#include <Wire.h>
#include <TPS55289.h>

#if defined(ARDUINO_ESP32S3_POWER_SMALL)
const int EN_PIN = GPIO_12V_EN;
const int INT_PIN = GPIO_12V_GOOD;  // PG_12: low = fault
const float SENSE_MOHM = 24;       // R313
const uint32_t MIN_MV = 6000;       // U501 needs 4.35 V or more
const uint32_t MAX_MV = 12000;      // the fans on this rail are 12 V parts
uint32_t mv = 12000, ma = 2000;
#else
const int EN_PIN = -1;
const int INT_PIN = -1;
const float SENSE_MOHM = 10;
const uint32_t MIN_MV = 800;
const uint32_t MAX_MV = 20000;
uint32_t mv = 5000, ma = 1000;
#endif

TPS55289 supply;

static void showStatus() {
  int s = supply.status();
  if (s < 0) {
    Serial.println("no answer (EN low?)");
    return;
  }
  bool on = supply.outputOn();
  Serial.printf("output %s, %.2f V, limit %.2f A, %s, flags: %s\n",
                on ? "on" : "off", supply.voltageSetting() / 1000.0f,
                supply.currentLimitMa(SENSE_MOHM) / 1000.0f,
                on ? TPS55289::operationName(s) : "-",
                TPS55289::statusString(s).c_str());
}

static bool supplyOn() {
  if (EN_PIN >= 0 && !supply.enable(true, 50)) return false;
  // The range can only be changed while the output is off.
  if (!supply.outputOn() && !supply.setRange(TPS55289::RANGE_20V))
    return false;
  if (!supply.setVoltage(mv) || !supply.setCurrentLimit(ma, SENSE_MOHM) ||
      !supply.output(true))
    return false;
  delay(10);        // soft start
  supply.status();  // drop flags from the start
  supply.clearFaultPending();
  supply.enableFaultInterrupt();
  return true;
}

static bool supplyOff() {
  supply.disableFaultInterrupt();
  bool ok = !supply.isEnabled() || supply.output(false);
  if (EN_PIN >= 0) supply.enable(false);
  return ok;
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Wire.begin();
  supply.begin(Wire, TPS55289::DEFAULT_ADDRESS, EN_PIN, INT_PIN);
  Serial.println("on | off | v volts | i amps | pfm | fpwm | status");
}

void loop() {
  if (supply.faultPending()) {
    supply.clearFaultPending();
    Serial.print("FB/INT went low: ");
    showStatus();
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
    ok = supplyOn();
  } else if (cmd == "off") {
    ok = supplyOff();
  } else if (cmd == "v") {
    uint32_t v = lroundf(arg.toFloat() * 1000);
    if (v < MIN_MV || v > MAX_MV) {
      Serial.printf("%.1f..%.1f V\n", MIN_MV / 1000.0f, MAX_MV / 1000.0f);
      return;
    }
    mv = v;  // used by the next "on"
    ok = !supply.isEnabled() || supply.setVoltage(mv);
  } else if (cmd == "i") {
    uint32_t a = lroundf(arg.toFloat() * 1000);
    float uv = a * SENSE_MOHM;
    if (uv < 500 || uv > 63500) {
      Serial.printf("%.2f..%.2f A\n", 0.5f / SENSE_MOHM, 63.5f / SENSE_MOHM);
      return;
    }
    ma = a;  // used by the next "on"
    ok = !supply.isEnabled() || supply.setCurrentLimit(ma, SENSE_MOHM);
  } else if (cmd == "pfm" || cmd == "fpwm") {
    ok = supply.setForcedPwm(cmd == "fpwm");
  } else if (cmd != "status") {
    Serial.println("?");
    return;
  }
  Serial.println(ok ? "ok" : "FAILED");
  showStatus();
}
