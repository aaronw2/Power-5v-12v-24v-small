// PowerBoardTest - hardware access for the Power-5v-12v-24v-small board
#include "hw.h"
#include "config.h"
#include "power.h"
#include "tests.h"  // logf()
#include <Wire.h>
#include <driver/temperature_sensor.h>

const RailInfo RAILS[RAIL_COUNT] = {
    {"5V", GPIO_5V_EN, GPIO_5V_GOOD},
    {"12V", GPIO_12V_EN, GPIO_12V_GOOD},
    {"36V", GPIO_36V_EN, GPIO_36V_OK},
};

const uint8_t BUTTON_PINS[4] = {GPIO_J205_2, GPIO_J205_3, GPIO_J205_4,
                                GPIO_J205_5};
const uint8_t J204_PINS[4] = {GPIO_J204_2, GPIO_J204_3, GPIO_J204_4,
                              GPIO_J204_5};

CYPD3177 pd;
LM51261A boost;
DRV81646 drv;

static SemaphoreHandle_t i2cMutex;
static bool railOn[RAIL_COUNT];
static uint32_t ledColor;
static bool pdStarted;

void i2cLock() {
  xSemaphoreTakeRecursive(i2cMutex, portMAX_DELAY);
}
void i2cUnlock() {
  xSemaphoreGiveRecursive(i2cMutex);
}

void hwBegin() {
  i2cMutex = xSemaphoreCreateRecursiveMutex();

  // Rails: 5V on (it powers the LED, J201-J204), 12V and 36V off.
  pinMode(GPIO_5V_EN, OUTPUT);
  digitalWrite(GPIO_5V_EN, HIGH);
  railOn[RAIL_5V] = true;
  pinMode(GPIO_12V_EN, OUTPUT);
  digitalWrite(GPIO_12V_EN, LOW);
  digitalWrite(GPIO_36V_EN, LOW);  // boost.begin() keeps this level
  pinMode(GPIO_36V_EN, OUTPUT);
  pinMode(GPIO_5V_GOOD, INPUT);  // external pull-ups to 3V3
  pinMode(GPIO_36V_OK, INPUT);
  // GPIO21 = PG_12 (TPS55289 FB/INT, open drain): R301 to the chip's VCC
  // and R302 to GND give about 2.85 V. No internal pull-up: FB/INT may not
  // go more than 0.3 V above VCC, which is 0 V while EN_12V is low. With
  // 12V off the pin reads low, so it only means something while 12V is on.
  pinMode(GPIO_12V_GOOD, INPUT);

  pinMode(GPIO_PWR_SW_FAULT, INPUT);
  pinMode(GPIO_USBC_PWR, INPUT);
  pinMode(GPIO_I2C_INT, INPUT);
  pinMode(GPIO_TEMP_ALERT, INPUT);
  pinMode(GPIO_BOOT_BTN, INPUT_PULLUP);
  for (uint8_t p : BUTTON_PINS)
    pinMode(p, BUTTONS_ACTIVE_LOW ? INPUT_PULLUP : INPUT_PULLDOWN);
  for (uint8_t p : J204_PINS) {
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }

  // DRV81646 chain, bit-banged SPI mode 1 (3 us half period). Bit-banging
  // holds SDI high before the first clock, so SPISTAT is exact. MISO has a
  // 2.2k pull-up on the board. nFAULT counts glitches the tests check.
  drv.beginSoftware(SS, SCK, MOSI, MISO, 2, GPIO_PWR_SW_FAULT, 3);
  drv.enableFaultInterrupt();

  Wire.begin(SDA, SCL, 100000);
  if (!monBegin()) logf("INA3221 not answering: no current limits set");
  // 12V and 36V: EN is low here, so begin() does not talk to the chips yet.
  buckBegin();
  boost.begin(Wire, I2C_ADDR_LM51261A, GPIO_36V_EN, GPIO_36V_OK);
  pdStart();
  ledSet(0x101010);
}

// ---- USB-PD -----------------------------------------------------------------
static void pdEvent(const Event &e) {
  if (e.async && e.code != EVT_PS_RDY && e.code != EVT_ACCEPT)
    logf("USB-PD event: %s", responseName(e.code));
}

bool pdStart() {
  I2CGuard g;
  if (pdStarted) return pd.isConnected();
  // Interrupt only sets a flag; pdPoll() reads the events.
  pdStarted = pd.begin(Wire, I2C_ADDR_CYPD3177, GPIO_PD_INT);
  if (pdStarted) pd.onEvent(pdEvent);
  return pdStarted;
}

void pdPoll() {
  if (!pdStarted) return;
  I2CGuard g;
  pd.poll();  // returns at once when HPI_INT is high
}

bool pdSwitchOn() {
  return digitalRead(GPIO_USBC_PWR) == LOW;
}

// Current of the fixed source PDO at exactly mv, 0 if it isn't offered.
static uint32_t pdOfferedMa(uint32_t mv) {
  Pdo caps[CYPD3177::MAX_PDOS];
  int n = pd.cachedSourceCapabilities(caps, CYPD3177::MAX_PDOS);
  for (int i = 0; i < n; i++)
    if (caps[i].type == PDO_FIXED && caps[i].maxMv == mv) return caps[i].maxMa;
  return 0;
}

bool pdRequestVoltage(uint32_t mv, String &msg) {
  if (!pdStart()) {
    msg = "CYPD3177 not answering";
    return false;
  }
  // VBUS drops while the contract changes, so nothing may draw from it.
  safeState();
  railSet(RAIL_5V, false);

  Contract c;
  bool ok = false;
  {
    I2CGuard g;
    uint32_t ma = 0;
    uint8_t r = RESP_SUCCESS;
    if (mv) {
      Pdo caps[CYPD3177::MAX_PDOS];
      if (!pd.cachedSourceCapabilities(caps, CYPD3177::MAX_PDOS) &&
          pd.sourceCapabilities(caps, CYPD3177::MAX_PDOS)) {
        delay(300);  // Get_Source_Cap makes the chip negotiate again
        pd.poll();
      }
      ma = pdOfferedMa(mv);
    }
    if (mv && !ma) {
      msg = "the charger doesn't offer " + String(mv / 1000.0f, 0) +
            " V (see \"pd caps\"), contract not changed";
    } else {
      r = mv ? pd.requestFixed(mv, ma) : pd.restoreDefaultSinkPdos();
      if (r != RESP_SUCCESS) {
        msg = String("request failed: ") + responseName(r);
      } else {
        ok = pd.waitContract(c) && c.pd && (!mv || c.mv == mv);
        // Wait until VBUS is within 10 % of the contract and switched on.
        uint32_t t0 = millis();
        bool settled = false;
        while (ok && !settled && millis() - t0 < 1000) {
          uint32_t v = pd.busVoltageMv();
          settled = v * 10 >= c.mv * 9 && v * 10 <= c.mv * 11 && pdSwitchOn();
          if (!settled) delay(20);
        }
        ok = ok && settled;
        pd.contract(c);
        msg = String(ok ? "new contract " : "FAILED, now ") +
              String(c.mv / 1000.0f, 1) + " V / " + String(c.ma / 1000.0f, 2) +
              " A, VBUS " + String(c.vbusMv / 1000.0f, 1) + " V, VBUS switch " +
              (pdSwitchOn() ? "on" : "off");
      }
    }
  }
  railSet(RAIL_5V, true);
  return ok;
}

// ---- Rails ------------------------------------------------------------------
void railSet(Rail r, bool on) {
  if (r == RAIL_36V) {
    I2CGuard g;
    boost.enable(on, 20);  // waits for I2C, restores settings
  } else if (r == RAIL_12V) {
    if (on && !(railOn[r] && buckRunning())) {
      if (!buckStart()) logf("12V: TPS55289 not answering, output stays off");
    } else if (!on) {
      buckStop();
    }
  } else {
    digitalWrite(RAILS[r].enPin, on ? HIGH : LOW);
  }
  railOn[r] = on;
  if (r == RAIL_5V && on) {
    delay(20);
    ledRefresh();
  }
}
bool railEnabled(Rail r) {
  return railOn[r];
}
bool railGood(Rail r) {
  if (digitalRead(RAILS[r].goodPin) != HIGH) return false;
  if (r == RAIL_36V || !railOn[r]) return true;  // PG after disable: pin only
  if (r == RAIL_12V && !buckRunning()) return false;
  // PG_12 is only a fault output, so measure the rail.
  uint32_t want = r == RAIL_12V ? buckMv() : 5000, mv;
  int32_t ma;
  if (!monRead(r == RAIL_12V ? MON_12V : MON_5V, mv, ma)) return false;
  return mv * 100 >= want * (100 - RAIL_TOLERANCE_PCT) &&
         mv * 100 <= want * (100 + RAIL_TOLERANCE_PCT);
}

bool railWait(Rail r, bool wantGood, uint32_t timeoutMs) {
  uint32_t t0 = millis();
  do {
    if (railGood(r) == wantGood) return true;
    delay(5);
  } while (millis() - t0 < timeoutMs);
  return railGood(r) == wantGood;
}

bool driversPowered() {
  if (!railOn[RAIL_12V]) return false;
  uint32_t mv;
  int32_t ma;
  return monRead(MON_12V, mv, ma) && mv >= DRV_VM_MIN_MV;
}

void safeState() {
  if (driversPowered()) drv.allOff();  // no SPI without +12V
  for (uint8_t p : J204_PINS) digitalWrite(p, LOW);
  railSet(RAIL_36V, false);
  railSet(RAIL_12V, false);
  if (!railEnabled(RAIL_5V)) railSet(RAIL_5V, true);
}

// ---- LED --------------------------------------------------------------------
void ledSet(uint32_t rgb) {
  ledColor = rgb;
  rgbLedWrite(PIN_RGB_LED, (rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
}
uint32_t ledGet() {
  return ledColor;
}
void ledRefresh() {
  ledSet(ledColor);
}

// ---- I2C --------------------------------------------------------------------
bool i2cPresent(uint8_t addr) {
  i2cLock();
  Wire.beginTransmission(addr);
  bool ok = Wire.endTransmission() == 0;
  i2cUnlock();
  return ok;
}

int i2cScan(uint8_t *found, int maxFound) {
  int n = 0;
  for (uint8_t a = 0x08; a < 0x78; a++)
    if (i2cPresent(a) && n < maxFound) found[n++] = a;
  return n;
}

bool tmp102Read(float &celsius) {
  i2cLock();
  Wire.beginTransmission(I2C_ADDR_TMP102);
  Wire.write(0x00);  // temperature register
  bool ok = Wire.endTransmission(false) == 0 &&
            Wire.requestFrom((uint8_t)I2C_ADDR_TMP102, (uint8_t)2) == 2;
  if (ok) {
    uint8_t hi = Wire.read();  // the order of two reads in one expression
    uint8_t lo = Wire.read();  // is unspecified in C++
    int16_t raw = (int16_t)(hi << 8 | lo);
    celsius = (raw >> 4) * 0.0625f;  // 12-bit mode
  }
  i2cUnlock();
  return ok;
}

// Range 20-100 C (under 2 C error on the S3), as PowerBoardApp uses it.
// Installed on the first call; the driver allows one owner, so nothing
// here calls the core's temperatureRead().
bool chipTempRead(float &celsius) {
  static temperature_sensor_handle_t ts;
  static bool tried;
  if (!tried) {
    tried = true;
    temperature_sensor_config_t cfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(20, 100);
    if (temperature_sensor_install(&cfg, &ts) != ESP_OK) {
      ts = nullptr;
    } else if (temperature_sensor_enable(ts) != ESP_OK) {
      temperature_sensor_uninstall(ts);
      ts = nullptr;
    }
  }
  return ts && temperature_sensor_get_celsius(ts, &celsius) == ESP_OK;
}

// ---- Misc -------------------------------------------------------------------
bool buttonDown(int i) {
  return digitalRead(BUTTON_PINS[i]) == (BUTTONS_ACTIVE_LOW ? LOW : HIGH);
}
bool bootDown() {
  return digitalRead(GPIO_BOOT_BTN) == LOW;
}
void j204Write(int i, bool v) {
  digitalWrite(J204_PINS[i], v ? HIGH : LOW);
}
