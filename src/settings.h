#pragma once
#include <Arduino.h>

#ifndef FW_VERSION
#define FW_VERSION "v0.0.0-local"  // local builds; releases set the real version
#endif
#ifndef DEFAULT_GITHUB_REPO
#define DEFAULT_GITHUB_REPO ""
#endif

struct Settings {
  String ssid;
  String pass;
  String place;          // display name, e.g. "Brewer, Maine"
  float lat = NAN;
  float lon = NAN;
  bool fahrenheit = true;
  bool clock24 = false;
  uint16_t intervalMin = 30;   // weather refresh interval
  int8_t quietStart = 23;      // local hour, -1 = off
  int8_t quietEnd = 6;
  float indoorOffset = 0.0f;   // added to the indoor reading (in display units)
  uint8_t lowBattPct = 15;     // warning threshold
  String githubRepo;           // "owner/repo"
  String githubToken;          // only needed for private repos
  bool autoUpdate = true;

  bool hasWifi() const { return ssid.length() > 0; }
  bool hasLocation() const { return !isnan(lat) && !isnan(lon); }
  bool ready() const { return hasWifi() && hasLocation(); }
};

extern Settings settings;

void settingsLoad();
void settingsSave();
