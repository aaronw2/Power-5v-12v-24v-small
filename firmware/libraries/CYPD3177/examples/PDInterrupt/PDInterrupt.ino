// PDInterrupt - handle CYPD3177 events from the HPI_INT interrupt.
//
// On ESP32 a background task sleeps until HPI_INT falls, then reads the
// events and calls onPdEvent() - loop() never has to poll. On other cores the
// ISR only sets a flag and loop() calls poll() when it is set.
//
// Plug and unplug the charger, or change its voltage, to see events.
#include <Wire.h>
#include <CYPD3177.h>

#if defined(ARDUINO_ESP32S3_POWER)
#define PD_INT_PIN GPIO_PD_INT  // Power-5v-12v-24v board: GPIO48
#else
#define PD_INT_PIN 4  // set to the pin wired to the CYPD3177 HPI_INT output
#endif

CYPD3177 pd;
volatile uint32_t isrHits;

// Runs in interrupt context: no I2C, no Serial.
void IRAM_ATTR onPdIrq(void *) {
  isrHits = isrHits + 1;
}

// Runs in the event task (ESP32) or in loop() (others).
void onPdEvent(const cypd::Event &e) {
  if (!e.async) return;
  Serial.printf("[%lu ms] event 0x%02X %s\n", (unsigned long)millis(), e.code,
                cypd::responseName(e.code));
  if (e.code == cypd::EVT_SOURCE_CAPS) {
    cypd::Pdo caps[CYPD3177::MAX_PDOS];
    int n = pd.cachedSourceCapabilities(caps, CYPD3177::MAX_PDOS);
    for (int i = 0; i < n; i++)
      Serial.printf("    #%d %s\n", i + 1, caps[i].toString().c_str());
  }
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Wire.begin();
  pd.onEvent(onPdEvent);
  pd.onInterrupt(onPdIrq);
  if (!pd.begin(Wire, CYPD3177::DEFAULT_ADDRESS, PD_INT_PIN, true)) {
    Serial.println("CYPD3177 not found");
    return;
  }
  Serial.printf("interrupt on GPIO%d %s\n", PD_INT_PIN,
                pd.interruptEnabled() ? "attached" : "NOT attached");
#if defined(ESP32)
  pd.startEventTask();
#endif
}

void loop() {
#if !defined(ESP32)
  if (pd.interruptPending()) pd.poll();
#endif
  static uint32_t last;
  if (millis() - last > 10000) {
    last = millis();
    cypd::Contract c;
    pd.contract(c);  // safe from loop(): calls are serialised
    Serial.printf("interrupts %lu (ISR %lu), contract %.2f V %.2f A\n",
                  (unsigned long)pd.interruptCount(), (unsigned long)isrHits,
                  c.mv / 1000.0, c.ma / 1000.0);
  }
}
