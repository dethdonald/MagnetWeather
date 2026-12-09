#pragma once
#include <Arduino.h>

#define FORECAST_DAYS 6  // today + 5

// Plain-old-data so it can live in RTC memory across deep sleep.
struct WeatherData {
  // No default initializers on purpose: a constant-initialized POD in RTC memory
  // keeps its value across deep sleep. Use WeatherData w{}; for a zeroed copy.
  bool valid;
  bool fahrenheit;
  float temp, feels, wind;
  int16_t humidity;
  int16_t code;            // WMO weather code
  bool isDay;
  float hi[FORECAST_DAYS], lo[FORECAST_DAYS];
  int16_t dcode[FORECAST_DAYS];
  int16_t pop[FORECAST_DAYS];      // precipitation probability %
  uint8_t wday[FORECAST_DAYS];     // 0 = Sunday
  int32_t utcOffset;               // seconds, from Open-Meteo (DST aware)
  uint32_t fetchedAt;              // UTC epoch of the last good fetch
};

// Fetch the forecast; also sets the system clock from the HTTP Date header.
bool weatherFetch(float lat, float lon, bool fahrenheit, WeatherData &out);

// City search for the setup page. Returns a JSON array string.
String geocodeSearch(const String &query);

// First match for a saved place name (used when setup saved a city without coordinates).
bool geocodeFirst(const String &query, String &name, float &lat, float &lon);

// Helpers
const char *weatherText(int code);
int64_t daysFromCivil(int y, unsigned m, unsigned d);
