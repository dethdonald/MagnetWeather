#include "holidays.h"
#include <Preferences.h>
#include <time.h>

enum Kind : uint8_t { FIXED, NTH_WEEKDAY, LAST_WEEKDAY, EASTER };

struct Builtin {
  const char *id;
  const char *name;
  Kind kind;
  uint8_t month;  // 1-12
  uint8_t a;      // FIXED: day; NTH/LAST: weekday (0 = Sunday); EASTER: unused
  int8_t b;       // NTH: which (1-4); EASTER: days after Easter
  const char *text;
};

static const Builtin kBuiltins[] = {
    {"newyear", "New Year's Day", FIXED, 1, 1, 0, "Happy New Year!"},
    {"mlk", "Martin Luther King Jr. Day", NTH_WEEKDAY, 1, 1, 3, "Happy MLK Day!"},
    {"valentine", "Valentine's Day", FIXED, 2, 14, 0, "Happy Valentine's Day!"},
    {"presidents", "Presidents' Day", NTH_WEEKDAY, 2, 1, 3, "Happy Presidents' Day!"},
    {"stpatrick", "St. Patrick's Day", FIXED, 3, 17, 0, "Happy St. Patrick's Day!"},
    {"easter", "Easter", EASTER, 0, 0, 0, "Happy Easter!"},
    {"patriots", "Patriots' Day (Maine)", NTH_WEEKDAY, 4, 1, 3, "Happy Patriots' Day!"},
    {"mother", "Mother's Day", NTH_WEEKDAY, 5, 0, 2, "Happy Mother's Day!"},
    {"memorial", "Memorial Day", LAST_WEEKDAY, 5, 1, 0, "Happy Memorial Day"},
    {"father", "Father's Day", NTH_WEEKDAY, 6, 0, 3, "Happy Father's Day!"},
    {"juneteenth", "Juneteenth", FIXED, 6, 19, 0, "Happy Juneteenth!"},
    {"july4", "Independence Day", FIXED, 7, 4, 0, "Happy 4th of July!"},
    {"labor", "Labor Day", NTH_WEEKDAY, 9, 1, 1, "Happy Labor Day!"},
    {"columbus", "Indigenous Peoples' / Columbus Day", NTH_WEEKDAY, 10, 1, 2, "Happy Indigenous Peoples' Day"},
    {"halloween", "Halloween", FIXED, 10, 31, 0, "Happy Halloween!"},
    {"veterans", "Veterans Day", FIXED, 11, 11, 0, "Thank you, veterans"},
    {"thanksgiving", "Thanksgiving", NTH_WEEKDAY, 11, 4, 4, "Happy Thanksgiving!"},
    {"xmaseve", "Christmas Eve", FIXED, 12, 24, 0, "Merry Christmas Eve!"},
    {"christmas", "Christmas", FIXED, 12, 25, 0, "Merry Christmas!"},
    {"nye", "New Year's Eve", FIXED, 12, 31, 0, "Happy New Year's Eve!"},
};
static const size_t kBuiltinCount = sizeof kBuiltins / sizeof kBuiltins[0];

static int32_t utcOffset = 0;
void holidaysSetUtcOffset(int32_t s) { utcOffset = s; }

// ---- dates ----
static int weekday(int y, int m, int d) {  // 0 = Sunday (Sakamoto)
  static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if (m < 3) y -= 1;
  return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}
static int daysIn(int y, int m) {
  static const int n[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
  return m == 2 && leap ? 29 : n[m - 1];
}
static void easter(int y, int &m, int &d) {  // anonymous Gregorian algorithm
  int a = y % 19, b = y / 100, c = y % 100, dd = b / 4, e = b % 4, f = (b + 8) / 25,
      g = (b - f + 1) / 3, h = (19 * a + b - dd - g + 15) % 30, i = c / 4, k = c % 4,
      l = (32 + 2 * e + 2 * i - h - k) % 7, mm = (a + 11 * h + 22 * l) / 451;
  m = (h + l - 7 * mm + 114) / 31;
  d = ((h + l - 7 * mm + 114) % 31) + 1;
}
static void builtinDate(const Builtin &h, int y, int &m, int &d) {
  switch (h.kind) {
    case FIXED: m = h.month; d = h.a; break;
    case NTH_WEEKDAY: {
      m = h.month;
      int first = weekday(y, m, 1);
      d = 1 + (h.a - first + 7) % 7 + 7 * (h.b - 1);
      break;
    }
    case LAST_WEEKDAY: {
      m = h.month;
      int last = daysIn(y, m);
      d = last - (weekday(y, m, last) - h.a + 7) % 7;
      break;
    }
    case EASTER: easter(y, m, d); break;
  }
}

static int pvY = 0, pvM = 0, pvD = 0;
void holidaysPreviewDate(int y, int m, int d) { pvY = y; pvM = m; pvD = d; }
bool holidaysPreviewing() { return pvY != 0; }

static bool localDate(int &y, int &m, int &d) {
  if (pvY) {
    y = pvY; m = pvM; d = pvD;
    return true;
  }
  time_t now = time(nullptr);
  if (now < 1700000000) return false;
  time_t local = now + utcOffset;
  struct tm t;
  gmtime_r(&local, &t);
  y = t.tm_year + 1900; m = t.tm_mon + 1; d = t.tm_mday;
  return true;
}

// ---- stored settings ----
// {"o": {"<id>": {"t": "text", "on": false}}, "c": [{"n": "name", "m": 3, "d": 14, "t": "text", "on": true}]}
static void loadCfg(JsonDocument &cfg) {
  Preferences p;
  p.begin("hol", true);
  String s = p.getString("cfg", "{}");
  p.end();
  if (deserializeJson(cfg, s)) cfg.to<JsonObject>();
}

static String clip(const char *s) {
  String out;
  for (const char *c = s; *c && out.length() < HOLIDAY_TEXT_MAX; c++)
    if (*c >= 32 && *c < 127) out += *c;  // screen fonts are ASCII
  out.trim();
  return out;
}

static const char *todayId = nullptr;
const char *holidayTodayId() {
  holidayToday();
  return todayId;
}

const char *holidayToday() {
  todayId = nullptr;
  int y, m, d;
  if (!localDate(y, m, d)) return nullptr;
  static char buf[HOLIDAY_TEXT_MAX + 1];
  JsonDocument cfg;
  loadCfg(cfg);
  for (JsonObjectConst c : cfg["c"].as<JsonArrayConst>()) {
    if ((c["on"] | true) && (c["m"] | 0) == m && (c["d"] | 0) == d) {
      strlcpy(buf, c["t"] | "", sizeof buf);
      if (buf[0]) return buf;
    }
  }
  for (size_t i = 0; i < kBuiltinCount; i++) {
    const Builtin &h = kBuiltins[i];
    int hm, hd;
    builtinDate(h, y, hm, hd);
    if (hm != m || hd != d) continue;
    JsonObjectConst o = cfg["o"][h.id];
    if (!(o["on"] | true)) continue;
    strlcpy(buf, o["t"] | h.text, sizeof buf);
    todayId = h.id;
    return buf[0] ? buf : nullptr;
  }
  return nullptr;
}

void holidaysToJson(JsonDocument &out) {
  JsonDocument cfg;
  loadCfg(cfg);
  int y = 2026, m = 1, d = 1;
  int sy = pvY;
  pvY = 0;  // list the real next dates, even while previewing
  bool known = localDate(y, m, d);
  pvY = sy;
  out["today"] = known ? String(y) + "-" + m + "-" + d : String("");
  JsonArray list = out["items"].to<JsonArray>();
  for (size_t i = 0; i < kBuiltinCount; i++) {
    const Builtin &h = kBuiltins[i];
    JsonObjectConst o = cfg["o"][h.id];
    JsonObject it = list.add<JsonObject>();
    it["id"] = h.id;
    it["name"] = h.name;
    it["text"] = o["t"] | h.text;
    it["def"] = h.text;
    it["on"] = o["on"] | true;
    // the next time it comes round (this year, or next year if it has passed)
    int hm, hd, yy = y;
    builtinDate(h, yy, hm, hd);
    if (known && (hm < m || (hm == m && hd < d))) builtinDate(h, ++yy, hm, hd);
    it["m"] = hm;
    it["d"] = hd;
    it["y"] = yy;
  }
  for (JsonObjectConst c : cfg["c"].as<JsonArrayConst>()) {
    JsonObject it = list.add<JsonObject>();
    it["custom"] = true;
    it["name"] = c["n"] | "";
    it["text"] = c["t"] | "";
    it["on"] = c["on"] | true;
    it["m"] = c["m"] | 1;
    it["d"] = c["d"] | 1;
  }
}

bool holidaysFromJson(JsonVariantConst list) {
  if (!list.is<JsonArrayConst>()) return false;
  JsonDocument cfg;
  JsonObject o = cfg["o"].to<JsonObject>();
  JsonArray c = cfg["c"].to<JsonArray>();
  for (JsonObjectConst it : list.as<JsonArrayConst>()) {
    if (it["custom"] | false) {
      if (c.size() >= HOLIDAY_CUSTOM_MAX) continue;
      int m = it["m"] | 0, d = it["d"] | 0;
      if (m < 1 || m > 12 || d < 1 || d > 31) continue;
      JsonObject n = c.add<JsonObject>();
      n["n"] = clip(it["name"] | "");
      n["t"] = clip(it["text"] | "");
      n["m"] = m;
      n["d"] = d;
      n["on"] = it["on"] | true;
      continue;
    }
    const char *id = it["id"] | "";
    for (size_t i = 0; i < kBuiltinCount; i++) {
      if (strcmp(id, kBuiltins[i].id)) continue;
      String t = clip(it["text"] | kBuiltins[i].text);
      bool on = it["on"] | true;
      // only store what differs from the defaults
      if (on && t == kBuiltins[i].text) break;
      JsonObject e = o[kBuiltins[i].id].to<JsonObject>();
      if (t != kBuiltins[i].text) e["t"] = t;
      if (!on) e["on"] = false;
      break;
    }
  }
  String s;
  serializeJson(cfg, s);
  if (s.length() > 3900) return false;  // NVS string limit
  Preferences p;
  p.begin("hol", false);
  p.putString("cfg", s);
  p.end();
  return true;
}
