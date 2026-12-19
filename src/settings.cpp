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
  settings.intervalMin = prefs.getUShort("intv", 30);
  settings.quietStart = prefs.getChar("qs", 23);
  settings.quietEnd = prefs.getChar("qe", 6);
  settings.indoorOffset = prefs.getFloat("inoff", 0.0f);
  settings.warnDays = prefs.getUChar("warnd", 7);
  settings.battMah = prefs.getUShort("mah", 1000);
  settings.sleepUa = prefs.getUShort("slpua", 150);
  settings.githubRepo = prefs.getString("repo", DEFAULT_GITHUB_REPO);
  settings.githubToken = prefs.getString("tok", "");
  settings.msgGist = prefs.getString("gist", "");
  settings.autoUpdate = prefs.getBool("autoup", true);
  settings.rotation = prefs.getUChar("rot", 0) & 3;
  settings.dark = prefs.getBool("dark", false);
  prefs.end();
  if (settings.intervalMin < 10) settings.intervalMin = 10;
  if (settings.battMah < 100) settings.battMah = 100;
  if (settings.sleepUa < 5) settings.sleepUa = 5;
}

void settingsSave() {
  prefs.begin("wm", false);
  prefs.putString("ssid", settings.ssid);
  prefs.putString("pass", settings.pass);
  prefs.putString("place", settings.place);
  prefs.putFloat("lat", settings.lat);
  prefs.putFloat("lon", settings.lon);
  prefs.putBool("degF", settings.fahrenheit);
  prefs.putUShort("intv", settings.intervalMin);
  prefs.putChar("qs", settings.quietStart);
  prefs.putChar("qe", settings.quietEnd);
  prefs.putFloat("inoff", settings.indoorOffset);
  prefs.putUChar("warnd", settings.warnDays);
  prefs.putUShort("mah", settings.battMah);
  prefs.putUShort("slpua", settings.sleepUa);
  prefs.putString("repo", settings.githubRepo);
  prefs.putString("tok", settings.githubToken);
  prefs.putString("gist", settings.msgGist);
  prefs.putBool("autoup", settings.autoUpdate);
  prefs.putUChar("rot", settings.rotation);
  prefs.putBool("dark", settings.dark);
  prefs.end();
}
