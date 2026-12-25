// PDControl - change the USB-PD voltage/current from the serial console and
// watch the events.
//
//   caps                 get and list the source's PDOs
//   v <mV> <mA>          ask for a fixed voltage, e.g. "v 9000 2000"
//   range <min> <max> <mA>  accept any voltage in a range (variable PDO)
//   best <maxmV> <minmA> highest fixed voltage <= maxmV that gives at least
//   minmA pps <mV> <mA>        PPS request (needs a PPS source and
//   SINK_RDO_REQUEST support) default              back to the
//   resistor-configured defaults status               show the contract hard |
//   soft          send Hard_Reset / Soft_Reset fet on|off           sink FET
//   control (BCR-PLUS register; may be unsupported)
//
// Every change re-negotiates the contract: VBUS after the sink FET drops
// briefly. Turn off loads (on the Power-5v-12v-24v board: the 12 V and 36 V
// rails) before changing the voltage, and check that everything on VBUS is
// rated for the voltage you ask for.
#include <Wire.h>
#include <CYPD3177.h>

#if defined(ARDUINO_ESP32S3_POWER)
#define PD_INT_PIN GPIO_PD_INT  // Power-5v-12v-24v board: GPIO48
#else
#define PD_INT_PIN -1  // HPI_INT pin, or -1 to poll over I2C
#endif

CYPD3177 pd;

static void onPdEvent(const cypd::Event &e) {
  if (!e.async)
    return;  // command responses are returned by the calls themselves
  Serial.printf("[event 0x%02X] %s", e.code, cypd::responseName(e.code));
  if (e.code == cypd::EVT_CONTRACT_DONE && e.length >= 8) {
    uint32_t rdo = e.data[4] | e.data[5] << 8 | e.data[6] << 16 |
                   (uint32_t)e.data[7] << 24;
    Serial.printf(": %s, RDO 0x%08lX%s", (e.data[0] & 1) ? "ok" : "FAILED",
                  (unsigned long)rdo,
                  (e.data[0] & 2) ? ", capability mismatch" : "");
    uint8_t why = e.data[0] >> 2 & 7;
    if (why == 3 || why == 4) Serial.print(", rejected by the source");
    if (why == 5) Serial.print(", accepted but no PS_RDY");
  }
  Serial.println();
}

static void showContract() {
  cypd::Contract c;
  if (!pd.contract(c)) {
    Serial.println("read failed");
    return;
  }
  if (c.pd)
    Serial.printf("contract %.2f V %.2f A (PDO #%u %s), VBUS %.1f V\n",
                  c.mv / 1000.0, c.ma / 1000.0, c.rdo.position,
                  c.pdo.toString().c_str(), c.vbusMv / 1000.0);
  else
    Serial.printf("no PD contract, VBUS %.1f V, Type-C current %u mA\n",
                  c.vbusMv / 1000.0, c.rpCurrentMa);
}

static void result(uint8_t r) {
  Serial.printf("-> %s\n", cypd::responseName(r));
  if (r == cypd::RESP_SUCCESS) {
    cypd::Contract c;
    bool ok = pd.waitContract(c, 3000);
    Serial.printf("negotiation %s\n",
                  ok ? "succeeded" : "did not succeed (see events)");
    showContract();
  }
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Wire.begin();
  pd.onEvent(onPdEvent);
  if (!pd.begin(Wire, CYPD3177::DEFAULT_ADDRESS, PD_INT_PIN))
    Serial.println("CYPD3177 not found");
  showContract();
  Serial.println(
      "commands: caps | v mV mA | range min max mA | best maxmV minmA | pps mV "
      "mA | default | status | hard | soft | fet on|off");
}

void loop() {
  pd.poll();
  if (!Serial.available()) return;
  String line = Serial.readStringUntil('\n');
  line.trim();
  long a = 0, b = 0, c = 0;
  char cmd[12] = {0};
  sscanf(line.c_str(), "%11s %ld %ld %ld", cmd, &a, &b, &c);
  String k = cmd;
  if (k == "caps") {
    cypd::Pdo p[CYPD3177::MAX_PDOS];
    int n = pd.sourceCapabilities(p, CYPD3177::MAX_PDOS);
    if (!n)
      Serial.printf("failed: %s\n", cypd::responseName(pd.lastResponse()));
    for (int i = 0; i < n; i++)
      Serial.printf("  #%d %s\n", i + 1, p[i].toString().c_str());
  } else if (k == "v")
    result(pd.requestFixed(a, b));
  else if (k == "range")
    result(pd.requestRange(a, b, c));
  else if (k == "best") {
    uint32_t mv = 0;
    uint8_t r = pd.requestBest(a, b, &mv);
    Serial.printf("chose %.2f V\n", mv / 1000.0);
    result(r);
  } else if (k == "pps")
    result(pd.requestPps(a, b));
  else if (k == "default")
    result(pd.restoreDefaultSinkPdos());
  else if (k == "status")
    showContract();
  else if (k == "hard")
    Serial.println(cypd::responseName(pd.hardReset()));
  else if (k == "soft")
    Serial.println(cypd::responseName(pd.softReset()));
  else if (k == "fet") {
    String arg = line.substring(line.indexOf(' ') + 1);
    Serial.println(cypd::responseName(pd.setSinkFet(arg == "on")));
  } else
    Serial.println("?");
}
