#include "portal.h"
#include <ArduinoJson.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include "battlife.h"
#include "display.h"
#include "epd.h"
#include "net.h"
#include "pins.h"
#include "sensors.h"
#include "settings.h"
#include "updater.h"
#include "weather.h"
#include "web_page.h"
#include "web_holidays.h"
#include "holidays.h"
#include "message.h"

static WebServer server(80);
static DNSServer dns;
static String ap;
static String shownStaIp = "-";
static uint32_t restartAt = 0;
static const char *restartMsg = "Back to normal mode...";
static bool installPending = false;
static String installRepo, installToken;
static String uploadError;

static void sendJson(JsonDocument &doc, int code = 200) {
  String s;
  serializeJson(doc, s);
  server.send(code, "application/json", s);
}

static void sendError(const String &msg, int code = 400) {
  JsonDocument d;
  d["error"] = msg;
  sendJson(d, code);
}

static bool parseBody(JsonDocument &doc) {
  if (!server.hasArg("plain")) return true;
  return !deserializeJson(doc, server.arg("plain"));
}

static bool hotspotOn = false;

// The setup hotspot is only needed when the device can't reach the saved Wi-Fi
// (first setup, wrong password, network gone). Otherwise setup mode just stays
// awake on the home network and the page is reached at the device's address.
static void startHotspot() {
  if (hotspotOn) return;
  Serial.println("[setup] starting hotspot");
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
  WiFi.softAP(ap.c_str());
  dns.start(53, "*", IPAddress(192, 168, 4, 1));
  hotspotOn = true;
}

static void redrawSetupScreen() {
  String ip = WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : "";
  String key = ip + (hotspotOn ? "+ap" : "");
  if (key == shownStaIp) return;
  shownStaIp = key;
  drawSetupScreen(epd.canvas, hotspotOn ? ap.c_str() : "", ip.c_str(), FW_VERSION);
  epd.show(false);
}

static void handleState() {
  JsonDocument d;
  d["version"] = FW_VERSION;
  d["apName"] = ap;
  d["staConnected"] = WiFi.status() == WL_CONNECTED;
  d["staIp"] = WiFi.localIP().toString();
  JsonObject s = d["settings"].to<JsonObject>();
  s["ssid"] = settings.ssid;
  s["hasPass"] = settings.pass.length() > 0;
  s["place"] = settings.place;
  if (settings.hasLocation()) {
    s["lat"] = settings.lat;
    s["lon"] = settings.lon;
  } else {
    s["lat"] = nullptr;
    s["lon"] = nullptr;
  }
  s["fahrenheit"] = settings.fahrenheit;
  s["interval"] = settings.intervalMin;
  s["quietStart"] = settings.quietStart;
  s["quietEnd"] = settings.quietEnd;
  s["indoorOffset"] = settings.indoorOffset;
  s["warnDays"] = settings.warnDays;
  s["battMah"] = settings.battMah;
  s["sleepUa"] = settings.sleepUa;
  s["repo"] = settings.githubRepo;
  s["gist"] = settings.msgGist;
  s["msgStatus"] = messageStatus();
  s["hasToken"] = settings.githubToken.length() > 0;
  s["autoUpdate"] = settings.autoUpdate;
  s["rotation"] = settings.rotation;
  s["dark"] = settings.dark;

  BatteryReading b = readBattery();
  JsonObject jb = d["battery"].to<JsonObject>();
  jb["present"] = b.present;
  jb["percent"] = b.present ? b.percent : 0;
  jb["charging"] = b.charging;
  BatteryEstimate est = battlifeEstimate(b);
  if (est.known) {
    jb["daysLeft"] = roundf(est.daysLeft * 10) / 10;
    jb["estPercent"] = (int)lroundf(est.percent);
  }
  IndoorReading in = readIndoor();
  JsonObject ji = d["indoor"].to<JsonObject>();
  ji["ok"] = in.ok;
  if (in.ok) {
    float t = settings.fahrenheit ? in.tempC * 9 / 5 + 32 : in.tempC;
    ji["temp"] = roundf((t + settings.indoorOffset) * 10) / 10;
    ji["hum"] = (int)lroundf(in.humidity);
  }
  d["uploadError"] = uploadError;
  sendJson(d);
}

static void handleScan() {
  int n = WiFi.scanNetworks(false, false);
  JsonDocument d;
  JsonArray arr = d.to<JsonArray>();
  for (int i = 0; i < n && i < 25; i++) {
    String ssid = WiFi.SSID(i);
    if (ssid.isEmpty()) continue;
    bool dup = false;
    for (JsonObject o : arr)
      if (ssid == (const char *)o["ssid"]) dup = true;
    if (dup) continue;
    JsonObject o = arr.add<JsonObject>();
    o["ssid"] = ssid;
    o["rssi"] = WiFi.RSSI(i);
    o["secure"] = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
  }
  WiFi.scanDelete();
  sendJson(d);
}

static void handleConnect() {
  JsonDocument b;
  if (!parseBody(b)) return sendError("Bad request");
  String ssid = b["ssid"] | "";
  String pass = b["pass"] | "";
  if (ssid.isEmpty()) return sendError("Enter a network name");
  if (pass.isEmpty() && ssid == settings.ssid) pass = settings.pass;
  settings.ssid = ssid;  // kept in RAM; written to flash on Save
  settings.pass = pass;
  JsonDocument d;
  d["ok"] = true;
  sendJson(d);
  delay(100);
  WiFi.disconnect();
  WiFi.begin(ssid.c_str(), pass.c_str());
}

static void handleGeocode() {
  if (WiFi.status() != WL_CONNECTED)
    return sendError("The magnet isn't online yet - connect Wi-Fi above first.", 503);
  String r = geocodeSearch(server.arg("q"));
  if (r == "null") return sendError("Search failed", 502);
  server.send(200, "application/json", r);
}

static void handleSave() {
  JsonDocument b;
  if (!parseBody(b)) return sendError("Bad request");
  if (b["ssid"].is<const char *>()) {
    String ssid = b["ssid"].as<String>();
    if (ssid != settings.ssid) settings.pass = "";
    settings.ssid = ssid;
  }
  String pass = b["pass"] | "";
  if (pass.length()) settings.pass = pass;
  if (b["place"].is<const char *>()) settings.place = b["place"].as<String>();
  if (b["lat"].is<float>() && b["lon"].is<float>()) {
    settings.lat = b["lat"];
    settings.lon = b["lon"];
  } else if (b["place"].is<const char *>()) {
    settings.lat = NAN;  // new place without coordinates: looked up on the next connection
    settings.lon = NAN;
  }
  if (!b["fahrenheit"].isNull()) settings.fahrenheit = b["fahrenheit"];
  if (!b["interval"].isNull()) settings.intervalMin = constrain((int)b["interval"], 10, 360);
  if (!b["quietStart"].isNull()) settings.quietStart = constrain((int)b["quietStart"], -1, 23);
  if (!b["quietEnd"].isNull()) settings.quietEnd = constrain((int)b["quietEnd"], -1, 23);
  if (!b["indoorOffset"].isNull()) settings.indoorOffset = constrain((float)b["indoorOffset"], -20.0f, 20.0f);
  if (!b["warnDays"].isNull()) settings.warnDays = constrain((int)b["warnDays"], 1, 30);
  if (!b["battMah"].isNull()) settings.battMah = constrain((int)b["battMah"], 100, 10000);
  if (!b["sleepUa"].isNull()) settings.sleepUa = constrain((int)b["sleepUa"], 5, 5000);
  if (b["repo"].is<const char *>()) settings.githubRepo = b["repo"].as<String>();
  if (b["gist"].is<const char *>()) settings.msgGist = b["gist"].as<String>();
  String tok = b["tok"] | "";
  if (tok.length()) settings.githubToken = tok;
  if (!b["autoUpdate"].isNull()) settings.autoUpdate = b["autoUpdate"];
  if (!b["rotation"].isNull()) settings.rotation = (int)b["rotation"] & 3;
  if (!b["dark"].isNull()) settings.dark = b["dark"].as<bool>();

  if (!settings.hasWifi()) return sendError("Wi-Fi network is required");
  if (!settings.hasLocation() && settings.place.isEmpty()) return sendError("Location is required");
  settingsSave();
  JsonDocument d;
  d["ok"] = true;
  sendJson(d);
  restartAt = millis() + 1500;
}

static void handleExit() {
  settingsLoad();  // drop unsaved changes
  if (!settings.hasWifi() || (!settings.hasLocation() && settings.place.isEmpty()))
    return sendError("Nothing has been saved yet - fill in Wi-Fi and location, then Save.");
  JsonDocument d;
  d["ok"] = true;
  sendJson(d);
  restartMsg = "Leaving setup...";
  restartAt = millis() + 1000;
}

static void readRepoArgs(String &repo, String &token) {
  JsonDocument b;
  parseBody(b);
  repo = b["repo"] | settings.githubRepo;
  if (repo.isEmpty()) repo = settings.githubRepo;
  token = b["tok"] | "";
  if (token.isEmpty()) token = settings.githubToken;
}

static void handleUpdateCheck() {
  if (WiFi.status() != WL_CONNECTED) return sendError("Connect Wi-Fi first", 503);
  String repo, token;
  readRepoArgs(repo, token);
  UpdateInfo info = updaterCheck(repo, token);
  JsonDocument d;
  d["current"] = FW_VERSION;
  if (!info.ok || info.error.length()) {
    d["error"] = info.error;
  }
  d["latest"] = info.latest;
  d["available"] = info.available;
  sendJson(d);
}

static void handleUpdateInstall() {
  if (WiFi.status() != WL_CONNECTED) return sendError("Connect Wi-Fi first", 503);
  readRepoArgs(installRepo, installToken);
  installPending = true;
  JsonDocument d;
  d["ok"] = true;
  sendJson(d);
}

static void doInstall() {
  installPending = false;
  UpdateInfo info = updaterCheck(installRepo, installToken);
  if (!info.available) {
    uploadError = info.error.length() ? info.error : "Already up to date";
    return;
  }
  drawMessage(epd.canvas, "Updating...", ("Installing " + info.latest).c_str(), "Don't unplug");
  epd.show(false);
  String err;
  if (updaterInstall(info, installToken, err)) {
    drawMessage(epd.canvas, "Updated", ("Now running " + info.latest).c_str(), "Restarting...");
    epd.show(false);
    battlifeAccount(millis(), 0);
    battlifePersist(true);
    epd.powerOff();
    delay(200);
    ESP.restart();
  }
  uploadError = err;
  shownStaIp = "-";  // force the setup screen to redraw
}

static void handleUploadDone() {
  bool ok = !Update.hasError() && uploadError.isEmpty();
  server.send(200, "text/plain", ok ? "Firmware installed - restarting." : "Upload failed: " + uploadError);
  if (ok) {
    restartMsg = "Firmware installed...";
    restartAt = millis() + 1000;
  }
}

static void handleUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    uploadError = "";
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) uploadError = Update.errorString();
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (uploadError.isEmpty() && Update.write(up.buf, up.currentSize) != up.currentSize)
      uploadError = Update.errorString();
  } else if (up.status == UPLOAD_FILE_END) {
    if (uploadError.isEmpty() && !Update.end(true)) uploadError = Update.errorString();
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    uploadError = "aborted";
  }
}

static void handleCharged() {
  battlifeMarkCharged();
  JsonDocument d;
  d["ok"] = true;
  sendJson(d);
}

static void handleRoot() { server.send_P(200, "text/html", WEB_PAGE); }
static void handleHolidayPage() { server.send_P(200, "text/html", HOLIDAY_PAGE); }

static void handleHolidaysGet() {
  JsonDocument d;
  holidaysToJson(d);
  sendJson(d);
}

static void (*previewDraw)() = nullptr;
static bool previewActive = false;
void portalSetPreview(void (*draw)()) { previewDraw = draw; }

// Try a date on the real screen: {"y":2026,"m":12,"d":25} or {"clear":true}
static void handleHolidayTest() {
  JsonDocument b;
  if (!parseBody(b)) return sendError("Bad request");
  JsonDocument d;
  if (b["clear"] | false) {
    holidaysPreviewDate(0, 0, 0);
    previewActive = false;
    shownStaIp = "-";  // put the setup screen back
    redrawSetupScreen();
  } else {
    int y = b["y"] | 0, m = b["m"] | 0, dd = b["d"] | 0;
    if (y < 2000 || m < 1 || m > 12 || dd < 1 || dd > 31) return sendError("Pick a date");
    if (!previewDraw) return sendError("Preview isn't available");
    holidaysPreviewDate(y, m, dd);
    previewActive = true;
    previewDraw();
    const char *t = holidayToday();
    d["text"] = t ? t : "";
  }
  d["ok"] = true;
  sendJson(d);
}

// "Check now" on the setup page: read the gist straight away (needs the home Wi-Fi)
static void handleMessageCheck() {
  JsonDocument b;
  parseBody(b);
  if (b["gist"].is<const char *>()) settings.msgGist = b["gist"].as<String>();
  JsonDocument d;
  if (WiFi.status() != WL_CONNECTED) {
    d["status"] = "Not on the home Wi-Fi, so it can't reach GitHub from here";
  } else {
    messageFetch();
    d["status"] = messageStatus();
  }
  d["ok"] = true;
  sendJson(d);
}

static void handleHolidaysSave() {
  JsonDocument b;
  if (!parseBody(b)) return sendError("Bad request");
  if (!holidaysFromJson(b["items"])) return sendError("Couldn't save (too many or too long?)");
  JsonDocument d;
  d["ok"] = true;
  sendJson(d);
}

static void handleNotFound() {
  // Captive portal: send every unknown URL to the setup page
  server.sendHeader("Location", hotspotOn ? "http://192.168.4.1/" : "/", true);
  server.send(302, "text/plain", "");
}

void runSetupMode() {
  Serial.println("[setup] entering setup mode");
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);
  ap = apName();

  WiFi.persistent(false);
  if (settings.hasWifi()) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(settings.ssid.c_str(), settings.pass.c_str());
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(100);
  }
  if (WiFi.status() == WL_CONNECTED)
    Serial.printf("[setup] on home Wi-Fi, settings at http://%s\n", WiFi.localIP().toString().c_str());
  else
    startHotspot();
  if (MDNS.begin("weathermagnet")) MDNS.addService("http", "tcp", 80);

  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/holidays", HTTP_GET, handleHolidayPage);
  server.on("/api/holidays", HTTP_GET, handleHolidaysGet);
  server.on("/api/holidays", HTTP_POST, handleHolidaysSave);
  server.on("/api/holidays/test", HTTP_POST, handleHolidayTest);
  server.on("/api/message/check", HTTP_POST, handleMessageCheck);
  server.on("/api/scan", HTTP_GET, handleScan);
  server.on("/api/connect", HTTP_POST, handleConnect);
  server.on("/api/geocode", HTTP_GET, handleGeocode);
  server.on("/api/save", HTTP_POST, handleSave);
  server.on("/api/exit", HTTP_POST, handleExit);
  server.on("/api/battery/charged", HTTP_POST, handleCharged);
  server.on("/api/update/check", HTTP_POST, handleUpdateCheck);
  server.on("/api/update/install", HTTP_POST, handleUpdateInstall);
  server.on("/update", HTTP_POST, handleUploadDone, handleUpload);
  server.onNotFound(handleNotFound);
  server.begin();

  redrawSetupScreen();

  uint32_t lastScreenCheck = millis();
  uint32_t offlineSince = 0;
  while (true) {
    if (hotspotOn) dns.processNextRequest();
    // Lost the home Wi-Fi (or switched to a network that doesn't work): bring up
    // the hotspot after 20 s so the page can still be reached.
    if (!hotspotOn) {
      if (WiFi.status() == WL_CONNECTED) offlineSince = 0;
      else if (!offlineSince) offlineSince = millis();
      else if (millis() - offlineSince > 20000) startHotspot();
    }
    server.handleClient();
    if (installPending) doInstall();
    if (millis() - lastScreenCheck > 5000) {
      lastScreenCheck = millis();
      if (!previewActive) redrawSetupScreen();  // only refreshes if the home Wi-Fi IP changed
    }
    if (restartAt && (int32_t)(millis() - restartAt) > 0) {
      battlifeAccount(millis(), 0);  // setup mode keeps Wi-Fi on: count it
      battlifePersist(true);
      drawMessage(epd.canvas, "Setup done", restartMsg);
      epd.show(false);
      epd.powerOff();
      digitalWrite(PIN_LED, LOW);
      delay(100);
      ESP.restart();
    }
    delay(2);
  }
}
