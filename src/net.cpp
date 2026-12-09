#include "net.h"
#include <WiFi.h>
#include <esp_wifi.h>
#include "settings.h"

RTC_DATA_ATTR static uint8_t rtcBssid[6];
RTC_DATA_ATTR static int32_t rtcChannel = 0;

static bool waitFor(uint32_t ms) {
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < ms) delay(50);
  return WiFi.status() == WL_CONNECTED;
}

bool wifiConnect(uint32_t timeoutMs) {
  if (!settings.hasWifi()) return false;
  if (WiFi.getMode() == WIFI_OFF) WiFi.mode(WIFI_STA);
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  bool ok = false;
  if (rtcChannel > 0) {
    WiFi.begin(settings.ssid.c_str(), settings.pass.c_str(), rtcChannel, rtcBssid);
    ok = waitFor(min<uint32_t>(timeoutMs, 5000));
    if (!ok) {
      WiFi.disconnect();
      rtcChannel = 0;
    }
  }
  if (!ok) {
    WiFi.begin(settings.ssid.c_str(), settings.pass.c_str());
    ok = waitFor(timeoutMs);
  }
  if (ok) {
    rtcChannel = WiFi.channel();
    memcpy(rtcBssid, WiFi.BSSID(), 6);
    Serial.printf("[wifi] connected %s ch%d\n", WiFi.localIP().toString().c_str(), rtcChannel);
  } else {
    Serial.println("[wifi] connect failed");
  }
  return ok;
}

void wifiOff() {
  WiFi.disconnect(true, false);
  WiFi.mode(WIFI_OFF);
}

String apName() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char buf[24];
  snprintf(buf, sizeof buf, "WeatherMagnet-%02X%02X", mac[4], mac[5]);
  return String(buf);
}
