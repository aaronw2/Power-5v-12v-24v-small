// DRVOutputs - switch DRV81646 outputs from the serial console.
//
//   on <n> / off <n>   channel 1..8 (J501..J508 on the Power board)
//   set <hex>          all channels at once, bit0 = channel 1
//   read               states and faults
//   check              pulse every channel and verify it (loads attached)
//   parity             check the parity-error reporting
//
// The DRV81646 only talks while VM is above UVLO, so on the Power board the
// 12 V (VM1 -> U501) and 36 V (VM2 -> U502) rails are turned on first.
// Connect loads rated for those voltages before switching outputs on.
#include <SPI.h>
#include <DRV81646.h>

#if defined(ARDUINO_ESP32S3_POWER)
const int CS_PIN = GPIO_PWR_SW_CS;        // 10
const int FAULT_PIN = GPIO_PWR_SW_FAULT;  // 47, both devices
const int DEVICES = 2;                    // U501 (first), U502
const int RAIL_PINS[] = {GPIO_12V_EN, GPIO_36V_EN};
#else
const int CS_PIN = SS;
const int FAULT_PIN = -1;
const int DEVICES = 1;
const int RAIL_PINS[] = {-1, -1};
#endif

DRV81646 drv;

static void print(const DRV81646::Status &st) {
  Serial.printf("SPISTAT %s%s  on:", st.spiStat ? "ok" : "ERROR",
                st.noResponse ? "  NO RESPONSE (VM off?)" : "");
  for (int c = 0; c < drv.channels(); c++)
    if (drv.isOn(c, st)) Serial.printf(" %d", c + 1);
  Serial.print("  fault:");
  for (int c = 0; c < drv.channels(); c++)
    if (drv.hasFault(c, st)) Serial.printf(" %d", c + 1);
  Serial.printf("  nFAULT %s\n", drv.faultPinActive() ? "LOW" : "high");
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  for (int p : RAIL_PINS)
    if (p >= 0) {
      pinMode(p, OUTPUT);
      digitalWrite(p, HIGH);
    }
  delay(100);  // rails up, DRV out of UVLO
  SPI.begin();
  drv.begin(CS_PIN, DEVICES, SPI, 1000000, MISO, FAULT_PIN);
  drv.enableFaultInterrupt();
  drv.allOff();
  DRV81646::Status st;
  drv.read(st);
  print(st);
  Serial.println("on n | off n | set hex | read | check | parity");
}

void loop() {
  if (drv.faultPending()) {
    drv.clearFaultPending();
    DRV81646::Status st;
    drv.read(st);
    Serial.print("nFAULT interrupt: ");
    print(st);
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
  DRV81646::Status st;
  if (cmd == "on" || cmd == "off") {
    drv.set(arg.toInt() - 1, cmd == "on", &st);
    print(st);
  } else if (cmd == "set") {
    drv.write(strtoul(arg.c_str(), nullptr, 16), &st);
    print(st);
  } else if (cmd == "read") {
    drv.read(st);
    print(st);
  } else if (cmd == "check") {
    for (int c = 0; c < drv.channels(); c++) {
      bool ok = drv.checkChannel(c, 300, &st);
      Serial.printf("channel %d: %s  ", c + 1, ok ? "ok" : "FAIL");
      print(st);
    }
  } else if (cmd == "parity") {
    Serial.println(drv.testParityDetection() ? "parity error detected"
                                             : "parity error NOT detected");
  } else {
    Serial.println("?");
  }
}
