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
  uint16_t intervalMin = 30;   // weather refresh interval
  int8_t quietStart = 23;      // local hour, -1 = off
  int8_t quietEnd = 6;
  float indoorOffset = 0.0f;   // added to the indoor reading (in display units)
  uint8_t warnDays = 7;        // show the charge warning this many days before empty
  uint16_t battMah = 1000;     // battery capacity
  uint16_t sleepUa = 150;      // board current while asleep (measure it to improve estimates)
  String githubRepo;           // "owner/repo"
  String githubToken;          // only needed for private repos
  String msgGist;              // gist holding the remote message (ID or URL)
  bool autoUpdate = true;
  bool dark = false;           // white text on black
  uint8_t rotation = 0;        // 0 landscape, 1 portrait, 2 landscape flipped, 3 portrait flipped

  bool hasWifi() const { return ssid.length() > 0; }
  bool hasLocation() const { return !isnan(lat) && !isnan(lon); }
  bool ready() const { return hasWifi() && hasLocation(); }
};

extern Settings settings;

void settingsLoad();
void settingsSave();
