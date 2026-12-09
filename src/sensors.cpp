// AHT20 (indoor temp/humidity, 0x38) and MAX17048 (LiPo fuel gauge, 0x36)
// on the GPIO_D connector. If nothing answers, SDA/SCL are swapped once in
// case the wires went in the other way round.
#include "sensors.h"
#include <Wire.h>
#include "pins.h"

static const uint8_t AHT20_ADDR = 0x38;
static const uint8_t MAX17048_ADDR = 0x36;
static bool wireStarted = false;

static bool probe(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

void sensorsBegin() {
  if (wireStarted) return;
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 100000);
  if (!probe(AHT20_ADDR) && !probe(MAX17048_ADDR)) {
    Wire.end();
    Wire.begin(PIN_I2C_SCL, PIN_I2C_SDA, 100000);  // try swapped wiring
    if (probe(AHT20_ADDR) || probe(MAX17048_ADDR)) {
      Serial.println("[i2c] SDA/SCL swapped - using IO40 as SDA");
    } else {
      Wire.end();
      Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 100000);
    }
  }
  wireStarted = true;
}

// ---------------- AHT20 ----------------
static uint8_t ahtCrc(const uint8_t *d, int n) {
  uint8_t crc = 0xFF;
  for (int i = 0; i < n; i++) {
    crc ^= d[i];
    for (int b = 0; b < 8; b++) crc = (crc & 0x80) ? (crc << 1) ^ 0x31 : crc << 1;
  }
  return crc;
}

IndoorReading readIndoor() {
  IndoorReading r;
  sensorsBegin();
  if (!probe(AHT20_ADDR)) return r;

  // Calibrate if the status byte says it isn't
  Wire.requestFrom(AHT20_ADDR, (uint8_t)1);
  uint8_t status = Wire.available() ? Wire.read() : 0;
  if (!(status & 0x08)) {
    Wire.beginTransmission(AHT20_ADDR);
    Wire.write(0xBE); Wire.write(0x08); Wire.write(0x00);
    Wire.endTransmission();
    delay(10);
  }
  Wire.beginTransmission(AHT20_ADDR);
  Wire.write(0xAC); Wire.write(0x33); Wire.write(0x00);
  if (Wire.endTransmission() != 0) return r;

  uint8_t d[7] = {0};
  for (int tries = 0; tries < 10; tries++) {
    delay(tries == 0 ? 80 : 10);
    if (Wire.requestFrom(AHT20_ADDR, (uint8_t)7) != 7) continue;
    for (int i = 0; i < 7; i++) d[i] = Wire.read();
    if (!(d[0] & 0x80)) break;  // not busy
  }
  if (d[0] & 0x80) return r;
  if (ahtCrc(d, 6) != d[6]) return r;

  uint32_t rawH = ((uint32_t)d[1] << 12) | ((uint32_t)d[2] << 4) | (d[3] >> 4);
  uint32_t rawT = (((uint32_t)d[3] & 0x0F) << 16) | ((uint32_t)d[4] << 8) | d[5];
  r.humidity = rawH * 100.0f / 1048576.0f;
  r.tempC = rawT * 200.0f / 1048576.0f - 50.0f;
  r.ok = true;
  return r;
}

// ---------------- MAX17048 ----------------
static bool readReg16(uint8_t reg, uint16_t &out) {
  Wire.beginTransmission(MAX17048_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(MAX17048_ADDR, (uint8_t)2) != 2) return false;
  out = ((uint16_t)Wire.read() << 8) | Wire.read();
  return true;
}

BatteryReading readBattery() {
  BatteryReading b;
  sensorsBegin();
  uint16_t vcell, soc, crate;
  if (!readReg16(0x02, vcell) || !readReg16(0x04, soc)) return b;
  b.present = true;
  b.volts = vcell * 78.125e-6f;
  b.percent = constrain(soc / 256.0f, 0.0f, 100.0f);
  if (readReg16(0x16, crate)) {
    float pctPerHour = (int16_t)crate * 0.208f;
    b.charging = pctPerHour > 1.0f;
  }
  return b;
}
