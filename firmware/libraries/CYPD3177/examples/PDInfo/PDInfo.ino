// PDInfo - print the CYPD3177 status, the active contract and the source's
// capabilities.
//
// Warning: asking for the source capabilities makes the CYPD3177 re-negotiate,
// so VBUS (after the sink FET) can drop for a moment. Power the MCU from
// something that survives that (on the Power-5v-12v-24v board the 3.3 V rail
// runs from VUSB, before the FET, so it does).
#include <Wire.h>
#include <CYPD3177.h>

#if defined(ARDUINO_ESP32S3_POWER)
#define PD_INT_PIN GPIO_PD_INT  // Power-5v-12v-24v board: GPIO48
#else
#define PD_INT_PIN -1  // HPI_INT pin, or -1 to poll over I2C
#endif

CYPD3177 pd;

static void printContract() {
  cypd::Contract c;
  if (!pd.contract(c)) {
    Serial.println("contract: read failed");
    return;
  }
  Serial.printf("VBUS %.1f V, attached %s, ", c.vbusMv / 1000.0,
                c.attached ? "yes" : "no");
  if (c.pd)
    Serial.printf("PD contract %.2f V %.2f A from PDO #%u: %s%s\n",
                  c.mv / 1000.0, c.ma / 1000.0, c.rdo.position,
                  c.pdo.toString().c_str(),
                  c.rdo.mismatch ? " [capability mismatch]" : "");
  else if (c.attached)
    Serial.printf("no PD contract, Type-C current %u mA\n", c.rpCurrentMa);
  else
    Serial.println("nothing attached");
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Wire.begin();
  if (!pd.begin(Wire, CYPD3177::DEFAULT_ADDRESS, PD_INT_PIN)) {
    Serial.println("CYPD3177 not found at 0x08");
    return;
  }
  Serial.printf("DEVICE_MODE 0x%02X, SILICON_ID 0x%04X\n", pd.deviceMode(),
                pd.siliconId());
  printContract();

  cypd::Pdo caps[CYPD3177::MAX_PDOS];
  int n = pd.sourceCapabilities(caps, CYPD3177::MAX_PDOS);
  if (!n) {
    Serial.printf("no source capabilities (%s)\n",
                  cypd::responseName(pd.lastResponse()));
  } else {
    Serial.printf("Source offers %d PDO(s):\n", n);
    for (int i = 0; i < n; i++)
      Serial.printf("  #%d  %s\n", i + 1, caps[i].toString().c_str());
    Serial.printf("Max %.2f V, max %.2f A, max %.1f W\n",
                  pd.maxSourceVoltageMv() / 1000.0,
                  pd.maxSourceCurrentMa() / 1000.0,
                  pd.maxSourcePowerMw() / 1000.0);
    if (caps[0].type == cypd::PDO_FIXED)
      Serial.printf("Source flags: %s%s%s\n",
                    caps[0].unconstrained ? "unconstrained-power " : "",
                    caps[0].usbComm ? "usb-comm " : "",
                    caps[0].dualRolePower ? "dual-role-power" : "");
  }
  delay(500);
  printContract();
}

void loop() {
  pd.poll();
  static uint32_t last;
  if (millis() - last > 5000) {
    last = millis();
    printContract();
  }
}
