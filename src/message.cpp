#include "message.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include "settings.h"

RTC_DATA_ATTR static char rtcMsg[MESSAGE_MAX + 1] = "";
RTC_DATA_ATTR static uint32_t rtcMsgExpires = 0;
RTC_DATA_ATTR static char rtcStatus[96] = "Not checked yet";
#define STATUS(...) snprintf(rtcStatus, sizeof rtcStatus, __VA_ARGS__)

static String gistId() {
  // accepts the ID or a full gist URL
  String id = settings.msgGist;
  id.trim();
  int slash = id.lastIndexOf('/');
  if (slash >= 0) id = id.substring(slash + 1);
  return id;
}

void messageFetch() {
  String id = gistId();
  if (id.isEmpty()) {
    rtcMsg[0] = 0;
    rtcMsgExpires = 0;
    STATUS("No gist ID set");
    return;
  }
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.useHTTP10(true);
  http.setTimeout(8000);
  if (!http.begin(client, "https://api.github.com/gists/" + id)) {
    STATUS("Couldn't start the request");
    return;
  }
  http.addHeader("Accept", "application/vnd.github+json");
  http.setUserAgent("weather-magnet");
  int code = http.GET();
  if (code != 200) {
    Serial.printf("[msg] gist fetch failed: HTTP %d\n", code);
    if (code == 404) STATUS("Gist not found (404): check the gist ID");
    else if (code == 403 || code == 429) STATUS("GitHub is rate-limiting (HTTP %d): try later", code);
    else if (code < 0) STATUS("Couldn't reach GitHub (%s)", http.errorToString(code).c_str());
    else STATUS("GitHub answered HTTP %d", code);
    http.end();
    return;
  }
  // Only keep the message file's content out of the (large) gist response
  JsonDocument filter;
  filter["files"]["message.json"]["content"] = true;
  JsonDocument gist;
  DeserializationError err = deserializeJson(gist, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (err) {
    Serial.printf("[msg] gist JSON: %s\n", err.c_str());
    STATUS("Couldn't read the gist (%s)", err.c_str());
    return;
  }
  const char *content = gist["files"]["message.json"]["content"] | "";
  JsonDocument msg;
  if (!*content || deserializeJson(msg, content)) {
    rtcMsg[0] = 0;
    rtcMsgExpires = 0;
    STATUS(*content ? "message.json isn't valid JSON" : "The gist has no message.json");
    return;
  }
  const char *text = msg["text"] | "";
  uint32_t expires = msg["expires"] | 0u;
  // the screen fonts are plain ASCII: drop anything else
  size_t n = 0;
  for (const char *p = text; *p && n < MESSAGE_MAX; p++)
    if (*p >= 32 && *p < 127) rtcMsg[n++] = *p;
  rtcMsg[n] = 0;
  rtcMsgExpires = expires;
  Serial.printf("[msg] \"%s\" until %u\n", rtcMsg, (unsigned)rtcMsgExpires);
  uint32_t now = time(nullptr);
  if (!rtcMsg[0]) STATUS("Checked: no message");
  else if (now < 1700000000u) STATUS("Got \"%.40s\", clock not set yet", rtcMsg);
  else if (now >= rtcMsgExpires) STATUS("Got \"%.40s\", but it has expired", rtcMsg);
  else STATUS("Showing \"%.40s\" for %u more min", rtcMsg, (unsigned)((rtcMsgExpires - now) / 60));
}

const char *messageStatus() { return rtcStatus; }

const char *messageActive() {
  if (!rtcMsg[0] || !rtcMsgExpires) return nullptr;
  uint32_t now = time(nullptr);
  if (now < 1700000000u || now >= rtcMsgExpires) return nullptr;
  return rtcMsg;
}

uint32_t messageExpiresAt() { return messageActive() ? rtcMsgExpires : 0; }
