// Minimal SSD1680 driver for the CrowPanel 2.13" (122 x 250 panel).
// Init/refresh sequences follow Elecrow's factory firmware.
#include "epd.h"
#include <SPI.h>
#include "pins.h"

Epd epd;

static SPIClass &epdSpi = SPI;
static const SPISettings kSpi(4000000, MSBFIRST, SPI_MODE0);
static const uint16_t kPanelW = 122;      // panel native width (source lines)
static const uint16_t kPanelH = 250;      // panel native height (gates)
static const uint16_t kRowBytes = 16;     // ceil(122 / 8)

void Epd::cmd(uint8_t c) {
  digitalWrite(PIN_EPD_DC, LOW);
  digitalWrite(PIN_EPD_CS, LOW);
  epdSpi.transfer(c);
  digitalWrite(PIN_EPD_CS, HIGH);
  digitalWrite(PIN_EPD_DC, HIGH);
}

void Epd::data(uint8_t d) {
  digitalWrite(PIN_EPD_CS, LOW);
  epdSpi.transfer(d);
  digitalWrite(PIN_EPD_CS, HIGH);
}

void Epd::waitBusy(uint32_t timeoutMs) {
  uint32_t t0 = millis();
  while (digitalRead(PIN_EPD_BUSY) == HIGH) {
    if (millis() - t0 > timeoutMs) {
      Serial.println("[epd] busy timeout");
      break;
    }
    delay(2);
  }
}

void Epd::reset() {
  digitalWrite(PIN_EPD_RST, HIGH);
  delay(10);
  digitalWrite(PIN_EPD_RST, LOW);
  delay(10);
  digitalWrite(PIN_EPD_RST, HIGH);
  delay(10);
  waitBusy();
  cmd(0x12);  // software reset
  waitBusy();
}

void Epd::powerOn() {
  if (powered) return;
  pinMode(PIN_EPD_POWER, OUTPUT);
  digitalWrite(PIN_EPD_POWER, HIGH);
  pinMode(PIN_EPD_CS, OUTPUT);
  pinMode(PIN_EPD_DC, OUTPUT);
  pinMode(PIN_EPD_RST, OUTPUT);
  pinMode(PIN_EPD_BUSY, INPUT);
  digitalWrite(PIN_EPD_CS, HIGH);
  epdSpi.begin(PIN_EPD_SCK, -1, PIN_EPD_MOSI, -1);
  epdSpi.beginTransaction(kSpi);
  delay(20);
  powered = true;
}

void Epd::initPanel(bool fast) {
  reset();
  cmd(0x01);  // driver output control: 250 gates
  data(0xF9); data(0x00); data(0x00);
  cmd(0x11);  // data entry: X+, Y+
  data(0x03);
  cmd(0x44);  // RAM X window 0..15 (bytes)
  data(0x00); data(0x0F);
  cmd(0x45);  // RAM Y window 0..249
  data(0x00); data(0x00); data(0xF9); data(0x00);
  cmd(0x3C);  // border waveform
  data(0x01);
  cmd(0x18);  // internal temperature sensor
  data(0x80);
  if (fast) {
    // Elecrow's fast-refresh trick: load the LUT for a forced high temperature
    cmd(0x22); data(0xB1); cmd(0x20); waitBusy();
    cmd(0x1A); data(0x64); data(0x00);
    cmd(0x22); data(0x91); cmd(0x20); waitBusy();
  }
  cmd(0x4E); data(0x00);               // RAM X counter
  cmd(0x4F); data(0x00); data(0x00);   // RAM Y counter
  waitBusy();
}

void Epd::show(bool full) {
  powerOn();
  initPanel(!full);
  // Convert the canvas to panel RAM (Elecrow "USE_HORIZONTIAL 2" mapping):
  // panel column = canvas y, panel row = 249 - canvas x. RAM bit 0 = black.
  // Reads the canvas's raw (unrotated, 250 x 122) buffer, so whatever rotation the
  // drawing used (landscape or portrait) ends up on the panel correctly.
  const uint8_t *buf = canvas.getBuffer();
  const uint16_t stride = (SCREEN_W + 7) / 8;
  cmd(0x24);
  digitalWrite(PIN_EPD_CS, LOW);
  for (uint16_t row = 0; row < kPanelH; row++) {
    int16_t cx = SCREEN_W - 1 - row;
    for (uint16_t b = 0; b < kRowBytes; b++) {
      uint8_t out = 0xFF;
      for (uint8_t bit = 0; bit < 8; bit++) {
        int16_t cy = b * 8 + bit;
        if (cy < kPanelW && (buf[cy * stride + cx / 8] & (0x80 >> (cx & 7)))) out &= ~(0x80 >> bit);
      }
      epdSpi.transfer(out);
    }
  }
  digitalWrite(PIN_EPD_CS, HIGH);
  cmd(0x22);
  data(full ? 0xF7 : 0xC7);  // full: load LUT from OTP; fast: use loaded LUT
  cmd(0x20);
  waitBusy(full ? 15000 : 8000);
}

void Epd::powerOff() {
  if (!powered) return;
  cmd(0x10);  // deep sleep mode 1
  data(0x01);
  delay(5);
  epdSpi.endTransaction();
  epdSpi.end();
  // Don't back-power the panel through the data lines
  const int pins[] = {PIN_EPD_SCK, PIN_EPD_MOSI, PIN_EPD_CS, PIN_EPD_DC, PIN_EPD_RST};
  for (int p : pins) pinMode(p, INPUT);
  digitalWrite(PIN_EPD_POWER, LOW);
  powered = false;
}
