#pragma once
#include <Adafruit_GFX.h>
#include "sensors.h"
#include "weather.h"

struct ScreenState {
  const WeatherData *wx;   // may be invalid (no data yet)
  IndoorReading indoor;
  bool stale;              // last fetch failed; showing cached data
  const char *warning;     // charge warning banner text, or nullptr
  const char *message;     // remote message for the top bar, or nullptr
  const char *holidayIcon; // holiday id whose symbol replaces the house, or nullptr
  bool fahrenheit;
  float indoorOffset;      // display units
  uint32_t dividerSeed;    // new value each refresh -> differently wobbly divider lines
};

// All draw functions render into the given canvas (250 x 122, 1 = black).
void drawMainScreen(Adafruit_GFX &g, const ScreenState &s);
void drawSetupScreen(Adafruit_GFX &g, const char *apName, const char *staIp, const char *version);
void drawMessage(Adafruit_GFX &g, const char *title, const char *line1, const char *line2 = nullptr);
void drawChargeScreen(Adafruit_GFX &g, const BatteryReading &b);
