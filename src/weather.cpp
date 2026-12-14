#include "weather.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <sys/time.h>

// Howard Hinnant's days_from_civil
int64_t daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (int64_t)era * 146097 + (int64_t)doe - 719468;
}

// "Wed, 09 Dec 2026 20:03:12 GMT" -> epoch
static bool parseHttpDate(const String &s, time_t &out) {
  static const char *mons = "JanFebMarAprMayJunJulAugSepOctNovDec";
  int d, y, hh, mm, ss;
  char mon[4] = {0};
  int comma = s.indexOf(',');
  if (comma < 0) return false;
  if (sscanf(s.c_str() + comma + 1, " %d %3s %d %d:%d:%d", &d, mon, &y, &hh, &mm, &ss) != 6)
    return false;
  const char *p = strstr(mons, mon);
  if (!p) return false;
  unsigned m = (p - mons) / 3 + 1;
  out = (time_t)(daysFromCivil(y, m, d) * 86400LL + hh * 3600 + mm * 60 + ss);
  return true;
}

static bool httpGetJson(const String &url, JsonDocument &doc, JsonDocument *filter,
                        String *dateHeader) {
  HTTPClient http;
  http.setTimeout(10000);
  http.setConnectTimeout(6000);
  if (!http.begin(url)) return false;
  // HTTP/1.0 => the server sends the body plainly instead of in "chunked" pieces,
  // which the JSON parser can't read straight from the stream.
  http.useHTTP10(true);
  const char *keys[] = {"Date"};
  http.collectHeaders(keys, 1);
  int code = http.GET();
  if (code != 200) {
    Serial.printf("[http] %d for %s\n", code, url.c_str());
    http.end();
    return false;
  }
  if (dateHeader) *dateHeader = http.header("Date");
  DeserializationError err = filter
      ? deserializeJson(doc, http.getStream(), DeserializationOption::Filter(*filter))
      : deserializeJson(doc, http.getStream());
  http.end();
  if (err) {
    Serial.printf("[json] %s\n", err.c_str());
    return false;
  }
  return true;
}

bool weatherFetch(float lat, float lon, bool fahrenheit, WeatherData &out) {
  String url = "http://api.open-meteo.com/v1/forecast?latitude=" + String(lat, 4) +
               "&longitude=" + String(lon, 4) +
               "&current=temperature_2m,relative_humidity_2m,apparent_temperature,"
               "weather_code,is_day,wind_speed_10m"
               "&daily=weather_code,temperature_2m_max,temperature_2m_min,"
               "precipitation_probability_max"
               "&timezone=auto&forecast_days=" + String(FORECAST_DAYS);
  url += fahrenheit ? "&temperature_unit=fahrenheit&wind_speed_unit=mph"
                    : "&wind_speed_unit=kmh";

  JsonDocument doc;
  String date;
  if (!httpGetJson(url, doc, nullptr, &date)) return false;

  JsonObject cur = doc["current"];
  JsonObject daily = doc["daily"];
  if (cur.isNull() || daily.isNull()) return false;

  WeatherData w{};
  w.fahrenheit = fahrenheit;
  w.temp = cur["temperature_2m"] | 0.0f;
  w.feels = cur["apparent_temperature"] | w.temp;
  w.humidity = cur["relative_humidity_2m"] | 0;
  w.code = cur["weather_code"] | 0;
  w.isDay = (cur["is_day"] | 1) == 1;
  w.wind = cur["wind_speed_10m"] | 0.0f;
  w.utcOffset = doc["utc_offset_seconds"] | 0;

  for (int i = 0; i < FORECAST_DAYS; i++) {
    w.hi[i] = daily["temperature_2m_max"][i] | 0.0f;
    w.lo[i] = daily["temperature_2m_min"][i] | 0.0f;
    w.dcode[i] = daily["weather_code"][i] | 0;
    w.pop[i] = daily["precipitation_probability_max"][i] | 0;
    const char *ds = daily["time"][i] | "";
    int y, m, d;
    if (sscanf(ds, "%d-%d-%d", &y, &m, &d) == 3) {
      int64_t days = daysFromCivil(y, m, d);
      w.wday[i] = (uint8_t)(((days % 7) + 11) % 7);  // 1970-01-01 was a Thursday
    }
  }

  time_t now;
  if (parseHttpDate(date, now)) {
    struct timeval tv = {now, 0};
    settimeofday(&tv, nullptr);  // survives deep sleep (RTC timer keeps running)
  } else {
    now = time(nullptr);
  }
  w.fetchedAt = (uint32_t)now;
  w.valid = true;
  out = w;
  return true;
}

String geocodeSearch(const String &query) {
  String q = query;
  q.trim();
  String enc;
  for (char c : q) {
    if (isalnum((unsigned char)c)) enc += c;
    else if (c == ' ') enc += "%20";
    else { char b[4]; snprintf(b, sizeof b, "%%%02X", (uint8_t)c); enc += b; }
  }
  JsonDocument doc;
  if (!httpGetJson("http://geocoding-api.open-meteo.com/v1/search?count=6&language=en&format=json&name=" + enc,
                   doc, nullptr, nullptr))
    return "null";
  JsonDocument outDoc;
  JsonArray arr = outDoc.to<JsonArray>();
  for (JsonObject r : doc["results"].as<JsonArray>()) {
    JsonObject o = arr.add<JsonObject>();
    String name = r["name"] | "";
    const char *a1 = r["admin1"] | "";
    const char *cc = r["country_code"] | "";
    if (strlen(a1)) name += String(", ") + a1;
    if (strlen(cc)) name += String(", ") + cc;
    o["name"] = name;
    o["lat"] = r["latitude"];
    o["lon"] = r["longitude"];
  }
  String s;
  serializeJson(outDoc, s);
  return s;
}


bool geocodeFirst(const String &query, String &name, float &lat, float &lon) {
  String r = geocodeSearch(query);
  JsonDocument doc;
  if (deserializeJson(doc, r) || !doc.is<JsonArray>() || doc.as<JsonArray>().size() == 0) return false;
  JsonObject first = doc[0];
  name = first["name"] | query.c_str();
  lat = first["lat"] | NAN;
  lon = first["lon"] | NAN;
  return !isnan(lat) && !isnan(lon);
}
