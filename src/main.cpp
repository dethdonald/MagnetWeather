// Weather Magnet - CrowPanel ESP32-S3 2.13" e-paper fridge display
//
// Normal mode: wake -> read sensors -> fetch weather -> (daily) check GitHub for
// updates -> draw -> deep sleep until the next refresh.
// Setup mode: hold the side wheel pressed in for 10 s (or first boot) -> hotspot + web page, stays awake
// until "Save & finish".
#include <Arduino.h>
#include <driver/gpio.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <time.h>
#include "battlife.h"
#include "display.h"
#include "epd.h"
#include "net.h"
#include "pins.h"
#include "portal.h"
#include "sensors.h"
#include "settings.h"
#include "updater.h"
#include "weather.h"

static const uint32_t HOLD_FOR_SETUP_MS = 10000;
static const uint32_t UPDATE_CHECK_EVERY_S = 24 * 3600;
static const float CRITICAL_BATT_PCT = 3.0f;
static const int FULL_REFRESH_EVERY = 12;     // fast refreshes between full ones
static const uint32_t AWAKE_LIMIT_S = 90;     // safety net for normal mode

// Survive deep sleep
RTC_DATA_ATTR static WeatherData rtcWx;
RTC_DATA_ATTR static uint32_t rtcRefreshes = 0;
RTC_DATA_ATTR static uint32_t rtcLastUpdateCheck = 0;
RTC_DATA_ATTR static uint8_t rtcFailStreak = 0;
RTC_DATA_ATTR static bool rtcChargeScreenShown = false;
RTC_DATA_ATTR static bool rtcWarningShown = false;

[[noreturn]] static void sleepFor(uint32_t seconds);

static bool timeValid() { return time(nullptr) > 1700000000; }

static void safetyTimerCb(void *) {
  Serial.println("[main] awake too long - sleeping");
  sleepFor(settings.intervalMin * 60);
}

static esp_timer_handle_t safetyTimer = nullptr;

static void startSafetyTimer() {
  esp_timer_create_args_t args = {};
  args.callback = safetyTimerCb;
  args.name = "awake";
  if (esp_timer_create(&args, &safetyTimer) == ESP_OK)
    esp_timer_start_once(safetyTimer, AWAKE_LIMIT_S * 1000000ULL);
}

enum Press { PRESS_NONE, PRESS_SHORT, PRESS_SETUP };

// Called right after a wheel-press wake (or at power-on with the wheel held in).
static Press checkWheelHold() {
  pinMode(PIN_BTN_WAKE, INPUT_PULLUP);
  if (digitalRead(PIN_BTN_WAKE) == HIGH) return PRESS_SHORT;
  uint32_t t0 = millis();
  bool hinted = false;
  while (digitalRead(PIN_BTN_WAKE) == LOW) {
    uint32_t held = millis() - t0;
    if (!hinted && held > 1200) {
      hinted = true;
      drawMessage(epd.canvas, "Keep holding...", "Setup mode after 10 seconds", "Let go to just refresh");
      epd.show(false);  // ~2 s, the button is checked again afterwards
    }
    if (millis() - t0 >= HOLD_FOR_SETUP_MS) {
      drawMessage(epd.canvas, "Setup mode", "Starting hotspot...");
      epd.show(false);
      return PRESS_SETUP;
    }
    delay(20);
  }
  return PRESS_SHORT;
}

static bool inQuietHours(int hour) {
  int s = settings.quietStart, e = settings.quietEnd;
  if (s < 0 || e < 0 || s == e) return false;
  return s < e ? (hour >= s && hour < e) : (hour >= s || hour < e);
}

// Seconds until the next refresh, aligned to the interval and skipping quiet hours.
static uint32_t nextSleepSeconds(bool fetchOk) {
  uint32_t interval = settings.intervalMin * 60;
  if (!fetchOk) {
    // retry sooner after a failure: 5, 10, 20 min ... capped at the interval
    uint32_t retry = 300u << min<uint8_t>(rtcFailStreak > 0 ? rtcFailStreak - 1 : 0, 4);
    return min(retry, interval);
  }
  if (!timeValid()) return interval;
  int64_t local = (int64_t)time(nullptr) + rtcWx.utcOffset;
  uint32_t secs = interval - (uint32_t)(local % interval);
  if (secs < 120) secs += interval;
  // Quiet hours: if the next wake lands inside, sleep until the end of the window
  int64_t wake = local + secs;
  int hour = (int)((wake % 86400) / 3600);
  if (inQuietHours(hour)) {
    int64_t dayStart = wake - (wake % 86400);
    int64_t end = dayStart + (int64_t)settings.quietEnd * 3600;
    if (end <= wake) end += 86400;
    secs = (uint32_t)(end - local) + 30;
  }
  return secs;
}

[[noreturn]] static void sleepFor(uint32_t seconds) {
  battlifeAccount(millis(), seconds);
  epd.powerOff();
  wifiOff();
  Serial.printf("[main] sleeping %u s\n", seconds);
  Serial.flush();
  // Keep the display rail and LED off during deep sleep
  pinMode(PIN_EPD_POWER, OUTPUT);
  digitalWrite(PIN_EPD_POWER, LOW);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LOW);
  gpio_hold_en((gpio_num_t)PIN_EPD_POWER);
  gpio_hold_en((gpio_num_t)PIN_LED);
  gpio_deep_sleep_hold_en();
  esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_BTN_WAKE, 0);
  if (seconds > 0) esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ULL);
  esp_deep_sleep_start();
}

static bool maybeAutoUpdate(const BatteryReading &batt, const BatteryEstimate &est) {
  if (!settings.autoUpdate || settings.githubRepo.isEmpty() || !timeValid()) return false;
  uint32_t now = time(nullptr);
  if (rtcLastUpdateCheck && now - rtcLastUpdateCheck < UPDATE_CHECK_EVERY_S) return false;
  if (batt.present && batt.percent < 25 && !batt.charging) return false;  // not on a low battery
  if (est.known && est.daysLeft < 3) return false;
  rtcLastUpdateCheck = now;
  UpdateInfo info = updaterCheck(settings.githubRepo, settings.githubToken);
  Serial.printf("[update] current %s latest %s %s\n", FW_VERSION, info.latest.c_str(),
                info.error.c_str());
  if (!info.available) return false;
  if (safetyTimer) esp_timer_stop(safetyTimer);  // a download can take a while
  drawMessage(epd.canvas, "Updating...", ("Installing " + info.latest).c_str(), "Back in a minute");
  epd.show(false);
  String err;
  if (updaterInstall(info, settings.githubToken, err)) {
    battlifeAccount(millis(), 0);
    battlifePersist(true);
    epd.powerOff();
    ESP.restart();
  }
  Serial.printf("[update] failed: %s\n", err.c_str());
  if (safetyTimer) esp_timer_start_once(safetyTimer, AWAKE_LIMIT_S * 1000000ULL);
  return false;
}

void setup() {
  Serial.begin(115200);
  delay(10);
  gpio_deep_sleep_hold_dis();
  gpio_hold_dis((gpio_num_t)PIN_EPD_POWER);
  gpio_hold_dis((gpio_num_t)PIN_LED);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LOW);
  Serial.printf("\n[main] Weather Magnet %s\n", FW_VERSION);

  settingsLoad();
  battlifeBegin();
  esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
  bool coldBoot = cause == ESP_SLEEP_WAKEUP_UNDEFINED;
  if (coldBoot) {
    rtcWx.valid = false;
    rtcRefreshes = 0;
    rtcFailStreak = 0;
    rtcChargeScreenShown = false;
  }

  bool forceFull = coldBoot;
  bool setup = !settings.hasWifi() || (!settings.hasLocation() && settings.place.isEmpty());
  if (cause == ESP_SLEEP_WAKEUP_EXT0 || coldBoot) {
    Press p = checkWheelHold();
    if (p == PRESS_SETUP) setup = true;
    if (p == PRESS_SHORT && !coldBoot) {
      forceFull = true;  // manual refresh
      if (rtcWarningShown) {
        // Pressing the wheel while the charge warning shows = "I charged it"
        battlifeMarkCharged();
        rtcWarningShown = false;
        drawMessage(epd.canvas, "Battery charged?", "Charge warning cleared");
        epd.show(false);
      }
    }
  }
  if (setup) runSetupMode();

  startSafetyTimer();

  BatteryReading batt = readBattery();
  IndoorReading indoor = readIndoor();
  Serial.printf("[main] battery %s %.0f%% %.2fV%s, indoor %s %.1fC\n", batt.present ? "ok" : "none",
                batt.percent, batt.volts, batt.charging ? " charging" : "", indoor.ok ? "ok" : "none",
                indoor.tempC);

  // Nearly empty: show "please charge" once, then only wake hourly to check
  if (batt.present && batt.percent <= CRITICAL_BATT_PCT && !batt.charging) {
    if (!rtcChargeScreenShown) {
      drawChargeScreen(epd.canvas, batt);
      epd.show(true);
      rtcChargeScreenShown = true;
    }
    sleepFor(3600);
  }
  if (rtcChargeScreenShown) forceFull = true;
  rtcChargeScreenShown = false;

  bool ok = false;
  if (wifiConnect(10000)) {
    if (!settings.hasLocation() && settings.place.length()) {
      // A city was saved without coordinates: look it up now (first match)
      String name;
      float lat, lon;
      if (geocodeFirst(settings.place, name, lat, lon)) {
        settings.place = name;
        settings.lat = lat;
        settings.lon = lon;
        settingsSave();
      }
    }
    if (settings.hasLocation()) {
      WeatherData fresh{};
      ok = weatherFetch(settings.lat, settings.lon, settings.fahrenheit, fresh);
      if (ok) rtcWx = fresh;
    }
    if (ok) maybeAutoUpdate(batt, battlifeEstimate(batt));
  }
  wifiOff();
  rtcFailStreak = ok ? 0 : min<uint8_t>(rtcFailStreak + 1, 10);

  BatteryEstimate est = battlifeEstimate(batt);
  char warn[32] = "";
  if (est.known && est.daysLeft <= settings.warnDays) {
    int d = (int)floorf(est.daysLeft);
    if (d < 1) snprintf(warn, sizeof warn, "Charge me now!");
    else snprintf(warn, sizeof warn, "Charge me in ~%d day%s", d, d == 1 ? "" : "s");
  }
  rtcWarningShown = warn[0] != 0;
  Serial.printf("[batt] %s estimate: %.1f days left (%.0f%%)\n", est.fromGauge ? "gauge" : "usage",
                est.daysLeft, est.percent);

  ScreenState s{};
  s.wx = &rtcWx;
  s.indoor = indoor;
  s.stale = !ok;
  s.warning = rtcWarningShown ? warn : nullptr;
  s.fahrenheit = settings.fahrenheit;
  s.indoorOffset = settings.indoorOffset;
  s.dividerSeed = esp_random();
  drawMainScreen(epd.canvas, s);
  bool full = forceFull || (rtcRefreshes % FULL_REFRESH_EVERY == 0);
  epd.show(full);
  rtcRefreshes++;

  sleepFor(nextSleepSeconds(ok));
}

void loop() {}
