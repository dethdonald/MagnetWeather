#include "updater.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Update.h>
#include <WiFiClientSecure.h>
#include "settings.h"

// Note: TLS certificates are not verified (setInsecure) to keep this simple and
// independent of GitHub's CA changes. See README for how to tighten this.

static void addGithubHeaders(HTTPClient &http, const String &token, const char *accept) {
  http.addHeader("User-Agent", "weather-magnet");
  http.addHeader("Accept", accept);
  http.addHeader("X-GitHub-Api-Version", "2022-11-28");
  if (token.length()) http.addHeader("Authorization", "Bearer " + token);
}

static void parseVersion(const String &v, int out[3]) {
  out[0] = out[1] = out[2] = 0;
  const char *p = v.c_str();
  while (*p && !isdigit((unsigned char)*p)) p++;
  sscanf(p, "%d.%d.%d", &out[0], &out[1], &out[2]);
}

int compareVersions(const String &a, const String &b) {
  int va[3], vb[3];
  parseVersion(a, va);
  parseVersion(b, vb);
  for (int i = 0; i < 3; i++)
    if (va[i] != vb[i]) return va[i] - vb[i];
  return 0;
}

UpdateInfo updaterCheck(const String &repo, const String &token) {
  UpdateInfo info;
  if (repo.indexOf('/') < 1) {
    info.error = "GitHub repo not set (owner/repo)";
    return info;
  }
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(15000);
  if (!http.begin(client, "https://api.github.com/repos/" + repo + "/releases/latest")) {
    info.error = "Could not start request";
    return info;
  }
  http.useHTTP10(true);  // plain (not chunked) body so the JSON parser can stream it
  addGithubHeaders(http, token, "application/vnd.github+json");
  int code = http.GET();
  if (code != 200) {
    info.error = code == 404 ? "No releases found (or repo is private: add a token)"
                             : "GitHub returned " + String(code);
    http.end();
    return info;
  }
  JsonDocument filter;
  filter["tag_name"] = true;
  filter["assets"][0]["name"] = true;
  filter["assets"][0]["url"] = true;
  filter["assets"][0]["size"] = true;
  JsonDocument doc;
  DeserializationError err =
      deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (err) {
    info.error = String("Bad response: ") + err.c_str();
    return info;
  }
  info.ok = true;
  info.latest = doc["tag_name"] | "";
  for (JsonObject a : doc["assets"].as<JsonArray>()) {
    if (String(a["name"] | "") == "firmware.bin") {
      info.assetUrl = a["url"] | "";
      info.size = a["size"] | 0;
    }
  }
  if (info.assetUrl.isEmpty()) {
    info.error = "Release " + info.latest + " has no firmware.bin";
    return info;
  }
  info.available = compareVersions(info.latest, FW_VERSION) > 0;
  return info;
}

bool updaterInstall(const UpdateInfo &info, const String &token, String &error) {
  if (info.assetUrl.isEmpty()) {
    error = "Nothing to install";
    return false;
  }
  WiFiClientSecure client;
  client.setInsecure();

  // Step 1: ask the API for the asset; it answers with a redirect to a signed URL.
  String location;
  {
    HTTPClient http;
    http.setTimeout(15000);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    if (!http.begin(client, info.assetUrl)) {
      error = "Could not start request";
      return false;
    }
    addGithubHeaders(http, token, "application/octet-stream");
    const char *keys[] = {"Location"};
    http.collectHeaders(keys, 1);
    int code = http.GET();
    location = http.header("Location");
    http.end();
    if (code != 301 && code != 302 && code != 307) {
      error = "Asset request returned " + String(code);
      return false;
    }
  }

  // Step 2: download from the signed URL (no Authorization header here).
  HTTPClient http;
  http.setTimeout(20000);
  if (!http.begin(client, location)) {
    error = "Could not start download";
    return false;
  }
  http.useHTTP10(true);  // plain body with a length, streamed straight into flash
  http.addHeader("User-Agent", "weather-magnet");
  int code = http.GET();
  if (code != 200) {
    error = "Download returned " + String(code);
    http.end();
    return false;
  }
  int len = http.getSize();
  if (len <= 0) len = info.size;
  if (!Update.begin(len > 0 ? len : UPDATE_SIZE_UNKNOWN)) {
    error = String("Update.begin: ") + Update.errorString();
    http.end();
    return false;
  }
  size_t written = Update.writeStream(*http.getStreamPtr());
  http.end();
  if (len > 0 && written != (size_t)len) {
    Update.abort();
    error = "Download incomplete (" + String(written) + "/" + String(len) + ")";
    return false;
  }
  if (!Update.end(true)) {
    error = String("Update.end: ") + Update.errorString();
    return false;
  }
  return true;
}
