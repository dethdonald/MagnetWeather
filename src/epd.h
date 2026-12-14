#pragma once
#include <Adafruit_GFX.h>

// Landscape canvas: 250 x 122, 1 = black.
#define SCREEN_W 250
#define SCREEN_H 122

class Epd {
 public:
  GFXcanvas1 canvas{SCREEN_W, SCREEN_H};

  void powerOn();
  // full = true: slow full refresh (clears ghosting); false: fast refresh (~1.5 s)
  void show(bool full);
  void powerOff();  // panel deep sleep + cut power rail
  void selfTest();  // serial-log diagnostics for the panel connection

 private:
  void hwReset();
  bool waitBusy(const char *step, uint32_t timeoutMs = 10000);
  void bus(uint8_t d);
  void cmd(uint8_t c);
  void data(uint8_t d);
  void initFull();
  void initFast();
  void writeImage();
  bool powered = false;
};

extern Epd epd;
