// Weather Magnet - CrowPanel ESP32-S3 2.13" e-paper fridge display
//
// Normal mode: wake -> read sensors -> fetch weather -> (daily) check GitHub for
// updates -> draw -> deep sleep until the next refresh.
// Setup mode: hold the side wheel pressed in for 10 s (or first boot) -> hotspot + web page, stays awake
// until "Save & finish".
#include <Arduino.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <time.h>
#include "battlife.h"
#include "charge.h"
#include "message.h"
#include "holidays.h"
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
RTC_DATA_ATTR static bool rtcLastFetchOk = false;
RTC_DATA_ATTR static uint32_t rtcNextWakeAt = 0;  // UTC epoch of the next scheduled refresh
RTC_DATA_ATTR static uint32_t rtcRefreshAt = 0;   // next refresh while short USB checks run
RTC_DATA_ATTR static bool rtcUsbCheck = false;    // this timer wake is only a USB/LED check
static const uint32_t USB_CHECK_SECS = 120;

// The side wheel: press (refresh / hold for setup) and roll up / down (rotate screen)
static const gpio_num_t WHEEL_PINS[] = {(gpio_num_t)PIN_BTN_WAKE, (gpio_num_t)PIN_BTN_UP,
                                        (gpio_num_t)PIN_BTN_DOWN};
static const uint64_t WHEEL_MASK = (1ULL << PIN_BTN_WAKE) | (1ULL << PIN_BTN_UP) | (1ULL << PIN_BTN_DOWN);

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
  // a message that runs out before the next refresh: wake then to take it down
  uint32_t msgEnd = messageExpiresAt(), now = time(nullptr);
  if (msgEnd > now && msgEnd - now + 5 < interval) {
    uint32_t untilEnd = msgEnd - now + 5;
    int64_t localNow = (int64_t)now + rtcWx.utcOffset;
    uint32_t regular = interval - (uint32_t)(localNow % interval);
    if (untilEnd < regular) return max<uint32_t>(untilEnd, 60);
  }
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
  // Keep the display rail off and the LED as the charge state says during deep sleep
  pinMode(PIN_EPD_POWER, OUTPUT);
  digitalWrite(PIN_EPD_POWER, LOW);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, chargeLedOn() ? HIGH : LOW);
  // While charging, wake every 2 minutes (no Wi-Fi, no screen) to keep the LED
  // current; the real refresh still happens when it was due.
  rtcUsbCheck = false;
  if (chargeLedOn() && timeValid() && seconds > USB_CHECK_SECS + 60) {
    rtcRefreshAt = (uint32_t)time(nullptr) + seconds;
    rtcUsbCheck = true;
    seconds = USB_CHECK_SECS;
  }
  gpio_hold_en((gpio_num_t)PIN_EPD_POWER);
  gpio_hold_en((gpio_num_t)PIN_LED);
  gpio_deep_sleep_hold_en();
  // Wake on any wheel action (press or roll)
  for (gpio_num_t p : WHEEL_PINS) {
    rtc_gpio_pullup_en(p);
    rtc_gpio_pulldown_dis(p);
  }
  esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);  // keeps the pull-ups on
  esp_sleep_enable_ext1_wakeup(WHEEL_MASK, ESP_EXT1_WAKEUP_ANY_LOW);
  if (seconds > 0) esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ULL);
  rtcNextWakeAt = rtcUsbCheck ? rtcRefreshAt : (timeValid() ? (uint32_t)time(nullptr) + seconds : 0);
  esp_deep_sleep_start();
}

static bool maybeAutoUpdate(const BatteryReading &batt, const BatteryEstimate &est) {
  if (!settings.autoUpdate || settings.githubRepo.isEmpty() || !timeValid()) return false;
  // Test builds (from pushes/PRs, not releases) never replace themselves automatically
  if (strstr(FW_VERSION, "-dev") || strstr(FW_VERSION, "-local")) return false;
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

// Builds the main screen from the cached weather + fresh indoor reading, and draws it.
static void drawMain(const IndoorReading &indoor, const BatteryReading &batt, bool fetchOk,
                     bool full) {
  BatteryEstimate est = battlifeEstimate(batt);
  static char warn[32];
  warn[0] = 0;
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
  s.stale = !fetchOk;
  s.warning = rtcWarningShown ? warn : nullptr;
  holidaysSetUtcOffset(rtcWx.utcOffset);
  s.message = messageActive();
  s.holidayIcon = holidayTodayId();  // the day's symbol replaces the house
  if (!s.message || holidaysPreviewing()) {
    const char *h = holidayToday();
    if (h || holidaysPreviewing()) s.message = h;
  }
  s.fahrenheit = settings.fahrenheit;
  s.indoorOffset = settings.indoorOffset;
  s.dividerSeed = esp_random();
  epd.canvas.setRotation(settings.rotation);
  drawMainScreen(epd.canvas, s);
  epd.show(full);
  rtcRefreshes++;
}

// Wheel rolled: turn the screen 90 degrees and redraw from the saved weather (no Wi-Fi),
// then go back to sleep until the refresh that was already scheduled.
[[noreturn]] static void rotateAndRedraw(int dir) {
  settings.rotation = (settings.rotation + (dir > 0 ? 1 : 3)) & 3;
  settingsSave();
  Serial.printf("[main] rotation -> %d\n", settings.rotation);
  drawMain(readIndoor(), readBattery(), rtcLastFetchOk, true);
  // let the wheel settle so it doesn't wake us again straight away
  uint32_t t0 = millis();
  while (millis() - t0 < 1500 && (digitalRead(PIN_BTN_UP) == LOW || digitalRead(PIN_BTN_DOWN) == LOW))
    delay(20);
  uint32_t secs = settings.intervalMin * 60;
  if (timeValid() && rtcNextWakeAt > (uint32_t)time(nullptr) + 60)
    secs = rtcNextWakeAt - (uint32_t)time(nullptr);
  sleepFor(secs);
}

void setup() {
  Serial.begin(115200);
  delay(10);
  gpio_deep_sleep_hold_dis();
  gpio_hold_dis((gpio_num_t)PIN_EPD_POWER);
  gpio_hold_dis((gpio_num_t)PIN_LED);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, chargeLedOn() ? HIGH : LOW);
  Serial.printf("\n[main] Weather Magnet %s\n", FW_VERSION);

  settingsLoad();
  holidaysSetUtcOffset(rtcWx.utcOffset);
  battlifeBegin();
  epd.canvas.setRotation(settings.rotation);
  for (gpio_num_t p : WHEEL_PINS) {  // hand the wheel pins back from the RTC domain
    rtc_gpio_deinit(p);
    pinMode(p, INPUT_PULLUP);
  }
  esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
  uint64_t wheel = cause == ESP_SLEEP_WAKEUP_EXT1 ? esp_sleep_get_ext1_wakeup_status() : 0;
  bool coldBoot = cause == ESP_SLEEP_WAKEUP_UNDEFINED;
  // Short wake only to check USB power / the LED: back to sleep until the refresh
  if (cause == ESP_SLEEP_WAKEUP_TIMER && rtcUsbCheck && timeValid() &&
      (uint32_t)time(nullptr) + 30 < rtcRefreshAt) {
    chargeUpdate(readBattery());
    sleepFor(rtcRefreshAt - (uint32_t)time(nullptr));
  }
  if (coldBoot) {
    rtcWx.valid = false;
    rtcRefreshes = 0;
    rtcFailStreak = 0;
    rtcChargeScreenShown = false;
  }

  bool forceFull = coldBoot;
  bool setup = !settings.hasWifi() || (!settings.hasLocation() && settings.place.isEmpty());
  bool rolled = wheel & ((1ULL << PIN_BTN_UP) | (1ULL << PIN_BTN_DOWN));
  if (rolled && !(wheel & (1ULL << PIN_BTN_WAKE)) && !setup) {
    rotateAndRedraw((wheel & (1ULL << PIN_BTN_UP)) ? -1 : +1);  // screen turns with the wheel
  }
  if ((wheel & (1ULL << PIN_BTN_WAKE)) || coldBoot) {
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
  if (setup) {
    portalSetPreview([] { drawMain(readIndoor(), readBattery(), rtcLastFetchOk, true); });
    runSetupMode();
  }

  startSafetyTimer();

  BatteryReading batt = readBattery();
  bool usb = chargeUpdate(batt);
  IndoorReading indoor = readIndoor();
  Serial.printf("[main] battery %s %.0f%% %.2fV%s, indoor %s %.1fC\n", batt.present ? "ok" : "none",
                batt.percent, batt.volts, batt.charging ? " charging" : "", indoor.ok ? "ok" : "none",
                indoor.tempC);

  // Nearly empty: show "please charge" once, then only wake hourly to check
  if (batt.present && batt.percent <= CRITICAL_BATT_PCT && !batt.charging && !usb) {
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
    messageFetch();
    if (ok) maybeAutoUpdate(batt, battlifeEstimate(batt));
  }
  wifiOff();
  rtcFailStreak = ok ? 0 : min<uint8_t>(rtcFailStreak + 1, 10);

  rtcLastFetchOk = ok;
  drawMain(indoor, batt, ok, forceFull || (rtcRefreshes % FULL_REFRESH_EVERY == 0));

  sleepFor(nextSleepSeconds(ok));
}

void loop() {}
