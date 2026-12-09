#include "settings.h"
#include <Preferences.h>

Settings settings;
static Preferences prefs;

void settingsLoad() {
  prefs.begin("wm", true);
  settings.ssid = prefs.getString("ssid", "");
  settings.pass = prefs.getString("pass", "");
  settings.place = prefs.getString("place", "");
  settings.lat = prefs.getFloat("lat", NAN);
  settings.lon = prefs.getFloat("lon", NAN);
  settings.fahrenheit = prefs.getBool("degF", true);
  settings.clock24 = prefs.getBool("c24", false);
  settings.intervalMin = prefs.getUShort("intv", 30);
  settings.quietStart = prefs.getChar("qs", 23);
  settings.quietEnd = prefs.getChar("qe", 6);
  settings.indoorOffset = prefs.getFloat("inoff", 0.0f);
  settings.lowBattPct = prefs.getUChar("lowb", 15);
  settings.githubRepo = prefs.getString("repo", DEFAULT_GITHUB_REPO);
  settings.githubToken = prefs.getString("tok", "");
  settings.autoUpdate = prefs.getBool("autoup", true);
  prefs.end();
  if (settings.intervalMin < 10) settings.intervalMin = 10;
}

void settingsSave() {
  prefs.begin("wm", false);
  prefs.putString("ssid", settings.ssid);
  prefs.putString("pass", settings.pass);
  prefs.putString("place", settings.place);
  prefs.putFloat("lat", settings.lat);
  prefs.putFloat("lon", settings.lon);
  prefs.putBool("degF", settings.fahrenheit);
  prefs.putBool("c24", settings.clock24);
  prefs.putUShort("intv", settings.intervalMin);
  prefs.putChar("qs", settings.quietStart);
  prefs.putChar("qe", settings.quietEnd);
  prefs.putFloat("inoff", settings.indoorOffset);
  prefs.putUChar("lowb", settings.lowBattPct);
  prefs.putString("repo", settings.githubRepo);
  prefs.putString("tok", settings.githubToken);
  prefs.putBool("autoup", settings.autoUpdate);
  prefs.end();
}
