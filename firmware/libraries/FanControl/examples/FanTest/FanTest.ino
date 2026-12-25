// FanTest - drive the 5 V case fan on J602 and read its tach.
//
//   d <0-100>             set duty (manual mode); 0 = stop
//   min <0-100>           lowest running duty
//   max <0-100>           highest duty (current and noise limit)
//   kick <0-100> <ms>     start-up kick; ms = 0 turns it off
//   auto <off> <start> <full>
//                         temperature curve in °C, e.g. auto 45 50 70
//   t <celsius>           feed a temperature to the curve by hand
//   chip                  feed the ESP32's own temperature sensor instead
//   boost <seconds>       run at max duty for a while (e.g. 36 V motors on)
//   sweep                 step the duty 0-100 % and print the RPM at each
//                         step: use it to find the minimum duty
//   status                print the state once
//
// Power board: GPIO14 drives Q601 (BSS138), which pulls the fan's PWM wire
// low, so the PWM is inverted (handled by the library). GPIO7 reads the
// tach. Until begin() runs, Q601 is off and the fan runs at full speed.
#include <FanControl.h>

#if defined(GPIO_FAN_PWM)
const int PWM_PIN = GPIO_FAN_PWM;
#else
const int PWM_PIN = 14;  // FAN_PWM
#endif
#if defined(GPIO_FAN_TACH)
const int TACH_PIN = GPIO_FAN_TACH;
#else
const int TACH_PIN = 7;  // FAN_TACH
#endif

PwmFan fan;
bool useChipTemp = false;

static void onStall(PwmFan &f) {
  Serial.printf("FAN STALL: duty %.0f %%, %lu RPM\n", f.duty(),
                (unsigned long)f.rpm());
}

static void showStatus() {
  Serial.printf("duty %5.1f %% (asked %.0f, min %.0f, max %.0f)  %5lu RPM",
                fan.duty(), fan.requestedDuty(), fan.minDuty(), fan.maxDuty(),
                (unsigned long)fan.rpm());
  if (fan.automatic()) Serial.printf("  auto, %.1f °C", fan.temperature());
  if (fan.boosting()) Serial.print("  BOOST");
  if (fan.stalled()) Serial.print("  STALLED");
  Serial.println();
}

static void sweep() {
  Serial.println("duty  RPM");
  fan.setKick(0, 0);
  for (int d = 0; d <= 100; d += 10) {
    fan.setDuty(d);
    uint32_t t0 = millis();
    while (millis() - t0 < 3000) fan.update();  // settle, then measure
    Serial.printf("%3d %%  %lu\n", d, (unsigned long)fan.rpm());
  }
  fan.setKick(60, 500);
  fan.off();
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  if (!fan.begin(PWM_PIN, TACH_PIN, true, 0))
    Serial.println("PWM setup failed");
  fan.setMaxDuty(70);  // about 0.1 A on the DB03003; raise if needed
  fan.onStall(onStall);
  Serial.println(
      "d n | min n | max n | kick n ms | auto off start full |"
      " t c | chip | boost s | sweep | status");
}

void loop() {
  fan.update();

  static uint32_t lastPrint = 0;
  if (millis() - lastPrint >= 2000) {
    lastPrint = millis();
    if (useChipTemp) fan.setTemperature(temperatureRead());
    showStatus();
  }

  if (!Serial.available()) return;
  String line = Serial.readStringUntil('\n');
  line.trim();
  float a = 0, b = 0, c = 0;
  if (sscanf(line.c_str(), "d %f", &a) == 1) {
    fan.setDuty(a);
  } else if (sscanf(line.c_str(), "min %f", &a) == 1) {
    fan.setMinDuty(a);
  } else if (sscanf(line.c_str(), "max %f", &a) == 1) {
    fan.setMaxDuty(a);
  } else if (sscanf(line.c_str(), "kick %f %f", &a, &b) == 2) {
    fan.setKick(a, (uint32_t)b);
  } else if (sscanf(line.c_str(), "auto %f %f %f", &a, &b, &c) == 3) {
    fan.setCurve(a, b, c);
  } else if (sscanf(line.c_str(), "t %f", &a) == 1) {
    useChipTemp = false;
    fan.setTemperature(a);
  } else if (line == "chip") {
    useChipTemp = true;
  } else if (sscanf(line.c_str(), "boost %f", &a) == 1) {
    fan.boost((uint32_t)(a * 1000));
  } else if (line == "sweep") {
    sweep();
  } else if (line == "status") {
    showStatus();
  } else if (line.length()) {
    Serial.println("?");
  }
}
