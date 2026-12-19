#pragma once
#include <Adafruit_GFX.h>

// Draws a weather icon for a WMO weather code inside a size x size box.
void drawWeatherIcon(Adafruit_GFX &g, int code, bool day, int x, int y, int size);
void drawHouse(Adafruit_GFX &g, int x, int y, int size);
// The holiday's symbol (30 x 30) if there is one for this holiday id, else the house
void drawHouseOrHoliday(Adafruit_GFX &g, int x, int y, const char *holidayId);
void drawDrop(Adafruit_GFX &g, int x, int y, int h);
void drawBattery(Adafruit_GFX &g, int x, int y, float pct, bool present, bool charging);
void drawDegree(Adafruit_GFX &g, int x, int y, int r, int thick);
