// SSD1680 driver for the CrowPanel 2.13" (122 x 250 panel).
//
// This follows Elecrow's factory firmware step for step (it is known to work on this
// board): bit-banged SPI, a 100 ms settle after the panel power switch turns on, the
// same reset / init / refresh / sleep sequences. Each busy-wait logs how long it took
// so a stuck step shows up in the serial log.
#include "epd.h"
#include "pins.h"

Epd epd;

static const uint16_t kPanelW = 122;      // panel native width (source lines)
static const uint16_t kPanelH = 250;      // panel native height (gates)
static const uint16_t kRowBytes = 16;     // ceil(122 / 8)

// ---- low level (Elecrow spi.cpp) ----
void Epd::bus(uint8_t d) {
  digitalWrite(PIN_EPD_CS, LOW);
  for (uint8_t i = 0; i < 8; i++) {
    digitalWrite(PIN_EPD_SCK, LOW);
    digitalWrite(PIN_EPD_MOSI, (d & 0x80) ? HIGH : LOW);
    digitalWrite(PIN_EPD_SCK, HIGH);
    d <<= 1;
  }
  digitalWrite(PIN_EPD_CS, HIGH);
}

void Epd::cmd(uint8_t c) {
  digitalWrite(PIN_EPD_DC, LOW);
  bus(c);
  digitalWrite(PIN_EPD_DC, HIGH);
}

void Epd::data(uint8_t d) {
  digitalWrite(PIN_EPD_DC, HIGH);
  bus(d);
}

bool Epd::waitBusy(const char *step, uint32_t timeoutMs) {
  uint32_t t0 = millis();
  while (digitalRead(PIN_EPD_BUSY) != LOW) {
    if (millis() - t0 > timeoutMs) {
      Serial.printf("[epd] %s: busy timeout (BUSY still high after %u ms)\n", step, timeoutMs);
      return false;
    }
    delay(1);
  }
  delayMicroseconds(100);
  Serial.printf("[epd] %s ok (%u ms)\n", step, (unsigned)(millis() - t0));
  return true;
}

// ---- power ----
void Epd::powerOn() {
  if (powered) return;
  // GPIO 7 switches the panel's ground through a 2N7002 (HIGH = powered)
  pinMode(PIN_EPD_POWER, OUTPUT);
  digitalWrite(PIN_EPD_POWER, HIGH);
  pinMode(PIN_EPD_SCK, OUTPUT);
  pinMode(PIN_EPD_MOSI, OUTPUT);
  pinMode(PIN_EPD_RST, OUTPUT);
  pinMode(PIN_EPD_DC, OUTPUT);
  pinMode(PIN_EPD_CS, OUTPUT);
  pinMode(PIN_EPD_BUSY, INPUT);
  digitalWrite(PIN_EPD_CS, HIGH);
  digitalWrite(PIN_EPD_DC, HIGH);
  digitalWrite(PIN_EPD_RST, HIGH);
  Serial.printf("[epd] power on, BUSY=%d\n", digitalRead(PIN_EPD_BUSY));
  powered = true;
}

// Elecrow EPD_HW_SW_RESET
void Epd::hwReset() {
  delay(100);  // let the panel supply settle (the factory code waits 100 ms)
  digitalWrite(PIN_EPD_RST, HIGH);
  delay(10);
  digitalWrite(PIN_EPD_RST, LOW);
  delay(10);
  digitalWrite(PIN_EPD_RST, HIGH);
  delay(10);
  waitBusy("hw reset");
  cmd(0x12);  // software reset
  waitBusy("sw reset");
}

// Elecrow EPD_Init (full refresh setup)
void Epd::initFull() {
  hwReset();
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
  waitBusy("init");
  cmd(0x18);  // internal temperature sensor
  data(0x80);
  cmd(0x4E); data(0x00);
  cmd(0x4F); data(0x00); data(0x00);
}

// Elecrow EPD_HW_Init_Fast (fast refresh: LUT loaded for a forced high temperature),
// plus the RAM window/counters so the image lands exactly as in full mode.
void Epd::initFast() {
  delay(100);
  digitalWrite(PIN_EPD_RST, LOW);
  delay(10);
  digitalWrite(PIN_EPD_RST, HIGH);
  delay(10);
  cmd(0x12);  // SWRESET
  waitBusy("fast sw reset");
  cmd(0x18); data(0x80);
  cmd(0x22); data(0xB1);
  cmd(0x20);
  waitBusy("fast temp load");
  cmd(0x1A); data(0x64); data(0x00);
  cmd(0x22); data(0x91);
  cmd(0x20);
  waitBusy("fast lut load");
  cmd(0x11); data(0x03);
  cmd(0x44); data(0x00); data(0x0F);
  cmd(0x45); data(0x00); data(0x00); data(0xF9); data(0x00);
  cmd(0x4E); data(0x00);
  cmd(0x4F); data(0x00); data(0x00);
}

// Elecrow EPD_DisplayImage: canvas -> panel RAM (bit 0 = black).
// Panel column = canvas y, panel row = 249 - canvas x ("USE_HORIZONTIAL 2" mapping).
// Reads the canvas's raw (unrotated, 250 x 122) buffer, so landscape and portrait
// drawings both reach the panel correctly.
void Epd::writeImage() {
  const uint8_t *buf = canvas.getBuffer();
  const uint16_t stride = (SCREEN_W + 7) / 8;
  cmd(0x3C);
  data(0x01);
  cmd(0x24);
  for (uint16_t row = 0; row < kPanelH; row++) {
    int16_t cx = SCREEN_W - 1 - row;
    for (uint16_t b = 0; b < kRowBytes; b++) {
      uint8_t out = 0xFF;
      for (uint8_t bit = 0; bit < 8; bit++) {
        int16_t cy = b * 8 + bit;
        if (cy < kPanelW && (buf[cy * stride + cx / 8] & (0x80 >> (cx & 7)))) out &= ~(0x80 >> bit);
      }
      data(out);
    }
  }
}

void Epd::show(bool full) {
  powerOn();
  uint32_t t0 = millis();
  if (full) initFull();
  else initFast();
  writeImage();
  cmd(0x22);
  data(full ? 0xF4 : 0xC7);  // Elecrow EPD_Update (full) / EPD_Update_Fast
  cmd(0x20);
  waitBusy(full ? "full refresh" : "fast refresh", full ? 15000 : 8000);
  Serial.printf("[epd] %s refresh done in %u ms\n", full ? "full" : "fast", (unsigned)(millis() - t0));
}

// Elecrow EPD_Sleep, then cut the panel's power
void Epd::powerOff() {
  if (!powered) return;
  cmd(0x10);  // deep sleep mode 1
  data(0x01);
  cmd(0x3C);
  data(0x01);
  delay(20);
  // Don't back-power the panel through the data lines
  const int pins[] = {PIN_EPD_SCK, PIN_EPD_MOSI, PIN_EPD_CS, PIN_EPD_DC, PIN_EPD_RST};
  for (int p : pins) pinMode(p, INPUT);
  digitalWrite(PIN_EPD_POWER, LOW);
  powered = false;
}
