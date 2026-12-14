#pragma once
#include <Adafruit_GFX.h>

// Landscape canvas: 250 x 122, 1 = black.
#define SCREEN_W 250
#define SCREEN_H 122

// The CrowPanel 2.13" ships with one of two display controllers:
//   SSD1680  (original boards)  - BUSY high = busy
//   JD79661  (V1.2 boards)      - BUSY low  = busy, different commands
// The driver works out which one is fitted after the first reset.
class Epd {
 public:
  GFXcanvas1 canvas{SCREEN_W, SCREEN_H};

  void powerOn();
  // Every update is a full refresh; `full` is kept for callers.
  void show(bool full);
  void powerOff();  // panel deep sleep + cut power rail

 private:
  enum Chip : uint8_t { UNKNOWN = 0, SSD1680 = 1, JD79661 = 2 };
  Chip reset();
  bool waitIdle(const char *step, uint32_t timeoutMs);
  void bus(uint8_t d);
  void cmd(uint8_t c);
  void data(uint8_t d);
  void showSsd1680();
  void showJd79661();
  void writeImage(bool oneIsBlack);
  bool powered = false;
};

extern Epd epd;
