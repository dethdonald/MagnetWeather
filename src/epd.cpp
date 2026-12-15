// Display driver for the CrowPanel 2.13" (122 x 250 panel), following Elecrow's
// example firmware for both board versions (see epd.h). Bit-banged SPI as in
// Elecrow's spi.cpp; every wait logs how long it took.
#include "epd.h"
#include "jd79661_lut.h"
#include "pins.h"
#include "settings.h"

Epd epd;

static const uint16_t kPanelW = 122;   // panel native width (source lines)
static const uint16_t kPanelH = 250;   // panel native height (gates)
static const uint16_t kRowBytes = 16;  // bytes per panel row (128 bits)

// Remembered across deep sleep so the controller is only detected once per boot-up.
RTC_DATA_ATTR static uint8_t rtcChip = 0;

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

static inline bool busyNow(uint8_t chip) {
  int v = digitalRead(PIN_EPD_BUSY);
  return chip == 2 ? v == LOW : v == HIGH;  // JD79661 BUSY is active-low
}

// Waits for the panel to start the step (up to 20 ms) and then to finish.
bool Epd::waitIdle(const char *step, uint32_t timeoutMs) {
  uint32_t t0 = micros();
  long startedUs = -1;
  while (micros() - t0 < 20000) {
    if (busyNow(rtcChip)) {
      startedUs = (long)(micros() - t0);
      break;
    }
  }
  uint32_t m0 = millis();
  while (busyNow(rtcChip)) {
    if (millis() - m0 > timeoutMs) {
      Serial.printf("[epd] %s: still busy after %u ms\n", step, (unsigned)timeoutMs);
      return false;
    }
    delay(1);
  }
  delay(1);
  if (startedUs < 0) Serial.printf("[epd] %s: never went busy\n", step);
  else Serial.printf("[epd] %s ok in %u ms\n", step, (unsigned)(millis() - m0));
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
  powered = true;
}

// Hardware reset, then tell the two controllers apart: an SSD1680 finishes its reset
// within a few ms and drops BUSY; a JD79661 raises BUSY (= ready) and keeps it high.
Epd::Chip Epd::reset() {
  delay(100);  // let the panel supply settle (as Elecrow's code does)
  digitalWrite(PIN_EPD_RST, LOW);
  delay(10);
  digitalWrite(PIN_EPD_RST, HIGH);
  if (rtcChip == UNKNOWN) {
    uint32_t t0 = millis();
    rtcChip = JD79661;
    while (millis() - t0 < 300) {
      if (digitalRead(PIN_EPD_BUSY) == LOW && millis() - t0 > 5) {
        rtcChip = SSD1680;
        break;
      }
      delay(1);
    }
    Serial.printf("[epd] display controller: %s\n", rtcChip == JD79661 ? "JD79661 (V1.2 board)" : "SSD1680");
  } else {
    delay(100);
  }
  return (Chip)rtcChip;
}

// Canvas -> panel RAM. Panel column = canvas y, panel row = canvas x. Reads the canvas's raw 250 x 122 buffer, so landscape and
// portrait drawings both land correctly.
void Epd::writeImage(bool oneIsBlack) {
  if (settings.dark) oneIsBlack = !oneIsBlack;  // white on black
  const uint8_t *buf = canvas.getBuffer();
  const uint16_t stride = (SCREEN_W + 7) / 8;
  for (uint16_t row = 0; row < kPanelH; row++) {
    int16_t cx = row;  // row = 249 - x showed a mirror image on a V1.2 board
    for (uint16_t b = 0; b < kRowBytes; b++) {
      uint8_t black = 0;
      for (uint8_t bit = 0; bit < 8; bit++) {
        int16_t cy = b * 8 + bit;
        if (cy < kPanelW && (buf[cy * stride + cx / 8] & (0x80 >> (cx & 7)))) black |= 0x80 >> bit;
      }
      data(oneIsBlack ? black : (uint8_t)~black);
    }
  }
}

// ---- SSD1680 (Elecrow EPD_Init / EPD_DisplayImage / EPD_Update) ----
void Epd::showSsd1680() {
  waitIdle("hw reset", 2000);
  cmd(0x12);  // software reset
  waitIdle("sw reset", 2000);
  cmd(0x01); data(0xF9); data(0x00); data(0x00);  // 250 gates
  cmd(0x11); data(0x03);                          // data entry X+, Y+
  cmd(0x44); data(0x00); data(0x0F);              // RAM X 0..15
  cmd(0x45); data(0x00); data(0x00); data(0xF9); data(0x00);  // RAM Y 0..249
  cmd(0x3C); data(0x01);                          // border
  cmd(0x18); data(0x80);                          // internal temperature sensor
  cmd(0x4E); data(0x00);
  cmd(0x4F); data(0x00); data(0x00);
  cmd(0x24);
  writeImage(false);  // SSD1680: 0 = black
  cmd(0x22); data(0xF4);
  cmd(0x20);
  waitIdle("full refresh", 30000);
}

// ---- JD79661 (Elecrow v1.2 EPD_Init / EPD_DisplayImage / lut_GC / EPD_Update) ----
void Epd::showJd79661() {
  cmd(0x00); data(0xF7); data(0x8A);  // panel setting (scan directions)
  cmd(0x01); data(0x03); data(0x00); data(0x3F); data(0x3F); data(0x03);  // power setting
  cmd(0x03); data(0x00);
  cmd(0x06); data(0x27); data(0x27); data(0x2F);  // booster soft start
  cmd(0x30); data(0x0D);                          // PLL
  cmd(0x60); data(0x22);
  cmd(0x82); data(0x07);                          // VCOM
  cmd(0xE3); data(0x88);
  cmd(0x41); data(0x00);
  cmd(0x61); data(0x80); data(0x00); data(0xFA);  // resolution 128 x 250
  cmd(0x65); data(0x00); data(0x00); data(0x00);
  cmd(0x50); data(0xD7);                          // VCOM/data interval (image polarity)
  // "Old" image = all white, as in Elecrow's first refresh after EPD_Clear. Left
  // unwritten it holds random data after a reset, and the waveform then drives
  // each pixel from a random start, which looks like noise while refreshing.
  cmd(0x10);
  for (uint16_t i = 0; i < kPanelH * kRowBytes; i++) data(0xFF);
  cmd(0x13);
  writeImage(false);  // JD79661 with 0x50=D7: 0 = black (seen on a V1.2 board)

  auto lut = [this](uint8_t reg, const uint8_t *t) {
    cmd(reg);
    for (uint8_t i = 0; i < 56; i++) data(t[i]);
  };
  lut(0x20, kR20_GC);
  lut(0x21, kR21_GC);
  lut(0x24, kR24_GC);
  // Elecrow swaps the R22/R23 tables on every refresh *without* a reset in between.
  // We reset the controller before each refresh, so the first-refresh order is the
  // right one every time (the swapped order after a reset drew noise).
  lut(0x22, kR22_GC);
  lut(0x23, kR23_GC);

  cmd(0x17); data(0xA5);  // power on, refresh, power off
  waitIdle("full refresh", 30000);
}

void Epd::show(bool full) {
  (void)full;  // every update is a full refresh (reliable on both controllers)
  powerOn();
  uint32_t t0 = millis();
  if (reset() == JD79661) showJd79661();
  else showSsd1680();
  Serial.printf("[epd] refresh done in %u ms\n", (unsigned)(millis() - t0));
}

// Panel deep sleep, then cut the panel's power
void Epd::powerOff() {
  if (!powered) return;
  // never cut power in the middle of a refresh
  uint32_t t0 = millis();
  while (rtcChip != UNKNOWN && busyNow(rtcChip) && millis() - t0 < 30000) delay(5);
  if (rtcChip == JD79661) {
    cmd(0x07); data(0xA5);  // deep sleep
  } else if (rtcChip == SSD1680) {
    cmd(0x10); data(0x01);  // deep sleep mode 1
  }
  delay(20);
  // Don't back-power the panel through the data lines
  const int pins[] = {PIN_EPD_SCK, PIN_EPD_MOSI, PIN_EPD_CS, PIN_EPD_DC, PIN_EPD_RST};
  for (int p : pins) pinMode(p, INPUT);
  digitalWrite(PIN_EPD_POWER, LOW);
  powered = false;
}
