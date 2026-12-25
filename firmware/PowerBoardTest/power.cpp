// PowerBoardTest - 12 V converter U301 (TPS55289-Q1) and current monitor U302
// (INA3221). INA3221 register map: TI SBOS576C, section 7.6.
#include "power.h"
#include "config.h"
#include "hw.h"
#include <Wire.h>
#include <TPS55289.h>

// ---- TPS55289-Q1 ------------------------------------------------------------
// The current limit must be 0.5-63.5 mV across R313, or the chip can't be set.
static_assert(RAIL_12V_LIMIT_MA * R313_MOHM >= 500 &&
                  RAIL_12V_LIMIT_MA * R313_MOHM <= 63500,
              "RAIL_12V_LIMIT_MA is out of range for R313");

static TPS55289 buck;
static uint32_t buckSetting = RAIL_12V_MV;
static bool buckOn;

void buckBegin() {
  I2CGuard g;
  buck.begin(Wire, I2C_ADDR_TPS55289, GPIO_12V_EN, GPIO_12V_GOOD);
}

bool buckStart() {
  I2CGuard g;
  // The range can only be set while the output is off.
  buckOn = buck.enable(true, 50, false) && buck.output(false) &&
           buck.setRange(TPS55289::RANGE_20V) &&
           buck.setVoltage(buckSetting) &&
           buck.setCurrentLimit(RAIL_12V_LIMIT_MA, R313_MOHM) &&
           buck.output(true);
  if (!buckOn) buck.output(false);
  return buckOn;
}

void buckStop() {
  I2CGuard g;
  if (buckOn) buck.output(false);
  buckOn = false;
  buck.enable(false);
}

bool buckSetMv(uint32_t mv) {
  if (mv < RAIL_12V_MIN_MV || mv > RAIL_12V_MAX_MV) return false;
  buckSetting = mv;
  I2CGuard g;
  return !buckOn || buck.setVoltage(mv);
}
uint32_t buckMv() {
  return buckSetting;
}
bool buckRunning() {
  return buckOn;
}

// ---- INA3221 ----------------------------------------------------------------
#define MON_CONFIG 0x00
#define MON_SHUNT(ch) (0x01 + 2 * (ch))  // 40 uV per step, bits 15..3
#define MON_BUS(ch) (0x02 + 2 * (ch))    // 8 mV per step, bits 15..3
#define MON_CRIT_LIMIT(ch) (0x07 + 2 * (ch))
#define MON_WARN_LIMIT(ch) (0x08 + 2 * (ch))
#define MON_MASK 0x0F

static const struct {
  const char *name;
  uint32_t mohm, warnMa, critMa;
} MON[MON_COUNT] = {
    {"12V", R313_MOHM, RAIL_12V_WARN_MA, RAIL_12V_CRIT_MA},
    {"5V", R609_MOHM, RAIL_5V_WARN_MA, RAIL_5V_CRIT_MA},
    {"36V input", R402_MOHM, RAIL_36V_IN_WARN_MA, RAIL_36V_IN_CRIT_MA},
};

static bool monWrite(uint8_t reg, uint16_t v) {
  I2CGuard g;
  Wire.beginTransmission((uint8_t)I2C_ADDR_INA3221);
  Wire.write(reg);
  Wire.write((uint8_t)(v >> 8));
  Wire.write((uint8_t)(v & 0xFF));
  return Wire.endTransmission() == 0;
}
static bool monReg(uint8_t reg, uint16_t &v) {
  I2CGuard g;
  Wire.beginTransmission((uint8_t)I2C_ADDR_INA3221);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0 ||
      Wire.requestFrom((uint8_t)I2C_ADDR_INA3221, (uint8_t)2) != 2)
    return false;
  uint8_t hi = Wire.read();
  v = hi << 8 | (uint8_t)Wire.read();
  return true;
}
// mA x mOhm = uV
static uint16_t monLimit(uint32_t ma, uint32_t mohm) {
  return (ma * mohm / 40) << 3;
}

bool monBegin() {
  bool ok = true;
  for (int ch = 0; ch < MON_COUNT; ch++) {
    ok &= monWrite(MON_CRIT_LIMIT(ch), monLimit(MON[ch].critMa, MON[ch].mohm));
    ok &= monWrite(MON_WARN_LIMIT(ch), monLimit(MON[ch].warnMa, MON[ch].mohm));
  }
  // The alert pins follow the current (no latch), so a short overload doesn't
  // hide a DRV81646 fault on the shared line. The flags stay set until read.
  ok &= monWrite(MON_MASK, 0x0000);
  // All three channels, average of 4, 1.1 ms conversions, continuous.
  ok &= monWrite(MON_CONFIG, 0x7327);
  monFlags();
  return ok;
}

bool monRead(int ch, uint32_t &mv, int32_t &ma) {
  uint16_t shunt, bus;
  if (!monReg(MON_SHUNT(ch), shunt) || !monReg(MON_BUS(ch), bus)) return false;
  int32_t uv = ((int16_t)shunt >> 3) * 40;
  int32_t v = ((int16_t)bus >> 3) * 8;
  mv = v < 0 ? 0 : v;
  ma = uv / (int32_t)MON[ch].mohm;
  return true;
}

int monFlags() {
  uint16_t v;
  return monReg(MON_MASK, v) ? v : -1;
}

String powerFaults() {
  String s;
  int f = monFlags();
  for (int ch = 0; f >= 0 && ch < MON_COUNT; ch++) {
    if (f & MON_CRIT(ch))
      s += String(MON[ch].name) + " over " + MON[ch].critMa + " mA; ";
    else if (f & MON_WARN(ch))
      s += String(MON[ch].name) + " average over " + MON[ch].warnMa + " mA; ";
  }
  if (buckOn) {
    I2CGuard g;
    int b = buck.status();
    if (b < 0) {
      s += "TPS55289 not answering; ";
    } else {
      if (b & TPS55289::ST_SCP) s += "12V short circuit; ";
      if (b & TPS55289::ST_OCP) s += "12V current limit reached; ";
      if (b & TPS55289::ST_OVP) s += "12V overvoltage; ";
    }
  }
  return s;
}

String monText(int ch) {
  uint32_t mv;
  int32_t ma;
  if (!monRead(ch, mv, ma)) return "INA3221 not answering";
  return String(mv / 1000.0f, 2) + " V, " + String(ma / 1000.0f, 2) + " A";
}
