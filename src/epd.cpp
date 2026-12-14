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

// Waits for BUSY to go high (the panel started the step) and then low (done), and logs
// both. A short pause first makes sure BUSY has had time to rise after the command.
bool Epd::waitBusy(const char *step, uint32_t timeoutMs) {
  uint32_t t0 = micros();
  long roseUs = -1;
  while (micros() - t0 < 20000) {  // up to 20 ms for BUSY to rise
    if (digitalRead(PIN_EPD_BUSY) == HIGH) {
      roseUs = (long)(micros() - t0);
      break;
    }
  }
  uint32_t m0 = millis();
  while (digitalRead(PIN_EPD_BUSY) != LOW) {
    if (millis() - m0 > timeoutMs) {
      Serial.printf("[epd] %s: started after %ld us but still busy after %u ms\n", step, roseUs,
                    (unsigned)timeoutMs);
      return false;
    }
    delay(1);
  }
  delay(1);
  if (roseUs < 0) Serial.printf("[epd] %s: never went busy (command may not have run)\n", step);
  else Serial.printf("[epd] %s ok: started after %ld us, done in %u ms\n", step, roseUs,
                     (unsigned)(millis() - m0));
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
  // Fast refresh never finished on real hardware (panel stayed busy, nothing drawn),
  // so every update uses the full refresh Elecrow's firmware uses at startup.
  full = true;
  powerOn();
  uint32_t t0 = millis();
  if (full) initFull();
  else initFast();
  writeImage();
  cmd(0x22);
  data(full ? 0xF4 : 0xC7);  // Elecrow EPD_Update (full) / EPD_Update_Fast
  cmd(0x20);
  waitBusy(full ? "full refresh" : "fast refresh", 30000);
  Serial.printf("[epd] %s refresh done in %u ms\n", full ? "full" : "fast", (unsigned)(millis() - t0));
}

// Elecrow EPD_Sleep, then cut the panel's power
void Epd::powerOff() {
  if (!powered) return;
  // never cut power in the middle of a refresh
  uint32_t t0 = millis();
  while (digitalRead(PIN_EPD_BUSY) == HIGH && millis() - t0 < 30000) delay(5);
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

// ---- diagnostics (test builds) ----
// Reads BUSY with the internal pull-up and pull-down: if the reading just follows the
// pull, nothing is driving the line (ribbon not seated / panel not powered).
static int busyWithPull(int mode) {
  pinMode(PIN_EPD_BUSY, mode);
  delayMicroseconds(200);
  int v = digitalRead(PIN_EPD_BUSY);
  pinMode(PIN_EPD_BUSY, INPUT);
  return v;
}

static void busyReport(const char *when) {
  int up = busyWithPull(INPUT_PULLUP), down = busyWithPull(INPUT_PULLDOWN);
  const char *verdict = (up == 1 && down == 0) ? "FLOATING - nothing drives BUSY (ribbon/power?)"
                        : (up == down)          ? (up ? "driven HIGH (busy)" : "driven LOW (idle)")
                                                : "odd";
  Serial.printf("[diag] %-26s BUSY pull-up=%d pull-down=%d -> %s\n", when, up, down, verdict);
}

void Epd::selfTest() {
  Serial.println("[diag] ---- e-paper connection test ----");
  pinMode(PIN_EPD_POWER, OUTPUT);
  digitalWrite(PIN_EPD_POWER, LOW);
  pinMode(PIN_EPD_RST, OUTPUT);
  digitalWrite(PIN_EPD_RST, HIGH);
  delay(200);
  busyReport("panel power OFF:");
  powered = false;
  powerOn();
  delay(200);
  busyReport("panel power ON, idle:");
  digitalWrite(PIN_EPD_RST, LOW);
  delay(10);
  busyReport("reset held LOW:");
  digitalWrite(PIN_EPD_RST, HIGH);
  uint32_t t0 = millis();
  int last = digitalRead(PIN_EPD_BUSY), changes = 0;
  while (millis() - t0 < 2000) {
    int v = digitalRead(PIN_EPD_BUSY);
    if (v != last && changes < 8) {
      Serial.printf("[diag]   after reset: BUSY -> %d at %u ms\n", v, (unsigned)(millis() - t0));
      changes++;
    }
    last = v;
  }
  busyReport("2 s after reset:");
  cmd(0x12);
  delay(5);
  busyReport("5 ms after SW reset cmd:");
  delay(500);
  busyReport("0.5 s after SW reset cmd:");
  Serial.println("[diag] ---- end of test ----");
}
