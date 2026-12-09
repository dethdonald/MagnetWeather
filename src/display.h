#pragma once
#include <Adafruit_GFX.h>
#include "sensors.h"
#include "weather.h"

struct ScreenState {
  const WeatherData *wx;   // may be invalid (no data yet)
  IndoorReading indoor;
  BatteryReading battery;
  const char *place;
  bool stale;              // last fetch failed; showing cached data
  bool lowBattery;
  bool clock24;
  bool fahrenheit;
  float indoorOffset;      // display units
};

// All draw functions render into the given canvas (250 x 122, 1 = black).
void drawMainScreen(Adafruit_GFX &g, const ScreenState &s);
void drawSetupScreen(Adafruit_GFX &g, const char *apName, const char *staIp, const char *version);
void drawMessage(Adafruit_GFX &g, const char *title, const char *line1, const char *line2 = nullptr);
void drawChargeScreen(Adafruit_GFX &g, const BatteryReading &b);
