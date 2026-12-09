#include "battlife.h"
#include <Preferences.h>
#include <esp_system.h>
#include <time.h>
#include "settings.h"

static const uint32_t MAGIC = 0xBA77E201;
static const float AWAKE_MA = 100.0f;      // average draw while awake on Wi-Fi
static const float USABLE = 0.85f;         // usable fraction of the rated capacity
static const float AVG_WAKE_S = 7.0f;      // typical awake time per refresh (for forecasts)
static const uint32_t MIN_GAUGE_WINDOW_S = 18 * 3600;

struct BattState {
  uint32_t magic;
  float usedMah;           // model mode: charge used since the last full charge
  uint32_t chargedAt;      // UTC epoch of the last full charge (0 = unknown)
  float refPct;            // gauge mode: % at the reference point
  uint32_t refTime;        // gauge mode: when refPct was taken
  float ratePctPerDay;     // gauge mode: last measured drain rate (0 = unknown)
  uint32_t lastPersist;
};

RTC_DATA_ATTR static BattState st;

static bool timeValid() { return time(nullptr) > 1700000000; }
static uint32_t nowS() { return (uint32_t)time(nullptr); }

static void resetState() {
  st.magic = MAGIC;
  st.usedMah = 0;
  st.chargedAt = timeValid() ? nowS() : 0;
  st.refPct = NAN;
  st.refTime = 0;
  st.ratePctPerDay = 0;
  st.lastPersist = 0;
}

static bool loadFromFlash() {
  Preferences p;
  p.begin("batt", true);
  size_t n = p.getBytes("st", &st, sizeof st);
  p.end();
  return n == sizeof st && st.magic == MAGIC;
}

void battlifePersist(bool force) {
  uint32_t now = timeValid() ? nowS() : 0;
  if (!force && now && st.lastPersist && now - st.lastPersist < 86400) return;
  st.lastPersist = now;
  Preferences p;
  p.begin("batt", false);
  p.putBytes("st", &st, sizeof st);
  p.end();
}

void battlifeBegin() {
  esp_reset_reason_t r = esp_reset_reason();
  if (r == ESP_RST_DEEPSLEEP && st.magic == MAGIC) return;  // RTC memory is intact
  if (r == ESP_RST_POWERON || r == ESP_RST_BROWNOUT) {
    // Powered up from nothing: the battery was flat or just connected -> treat as full.
    resetState();
    battlifePersist(true);
    return;
  }
  // Software restart (update, setup saved, crash): carry on from the last save
  if (!loadFromFlash()) resetState();
}

void battlifeMarkCharged() {
  resetState();
  battlifePersist(true);
}

void battlifeAccount(uint32_t awakeMs, uint32_t sleepSeconds) {
  if (st.magic != MAGIC) resetState();
  st.usedMah += AWAKE_MA * awakeMs / 3600000.0f;
  st.usedMah += (settings.sleepUa / 1000.0f) * sleepSeconds / 3600.0f;
  if (st.chargedAt == 0 && timeValid()) st.chargedAt = nowS() - awakeMs / 1000;
  battlifePersist(false);
}

// Expected use per day from the schedule (interval + quiet hours) and the sleep current.
static float expectedMahPerDay() {
  float activeHours = 24.0f;
  int s = settings.quietStart, e = settings.quietEnd;
  if (s >= 0 && e >= 0 && s != e) activeHours -= (e - s + 24) % 24;
  float wakes = activeHours * 60.0f / settings.intervalMin;
  float awake = wakes * AWAKE_MA * AVG_WAKE_S / 3600.0f;
  float asleep = 24.0f * settings.sleepUa / 1000.0f;
  return awake + asleep;
}

BatteryEstimate battlifeEstimate(const BatteryReading &g) {
  if (st.magic != MAGIC) resetState();
  BatteryEstimate e;
  float capacity = settings.battMah * USABLE;
  uint32_t now = timeValid() ? nowS() : 0;

  if (g.present) {
    e.fromGauge = true;
    e.percent = g.percent;
    // New reference after charging (or the first reading)
    if (g.charging || isnan(st.refPct) || g.percent > st.refPct + 3.0f) {
      st.refPct = g.percent;
      st.refTime = now;
    } else if (now && st.refTime && now - st.refTime >= MIN_GAUGE_WINDOW_S &&
               st.refPct - g.percent >= 1.0f) {
      st.ratePctPerDay = (st.refPct - g.percent) / ((now - st.refTime) / 86400.0f);
    }
    if (g.charging) return e;  // no warning while charging
    float perDay = st.ratePctPerDay > 0 ? st.ratePctPerDay
                                        : expectedMahPerDay() / capacity * 100.0f;
    e.daysLeft = g.percent / perDay;
    e.known = true;
    return e;
  }

  // No gauge: charge counting
  float remaining = capacity - st.usedMah;
  if (remaining < 0) remaining = 0;
  float perDay = expectedMahPerDay();
  if (now && st.chargedAt && now - st.chargedAt > 2 * 86400) {
    float measured = st.usedMah / ((now - st.chargedAt) / 86400.0f);
    if (measured > 0) perDay = measured;
  }
  e.percent = remaining / capacity * 100.0f;
  e.daysLeft = remaining / perDay;
  e.known = true;
  return e;
}
