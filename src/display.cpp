#include "display.h"
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "icons.h"

static const uint16_t BLK = 1, WHT = 0;
static const int SPLIT_X = 176;  // left: now, right: 5-day

static const char *kDays[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};

static int textWidth(Adafruit_GFX &g, const char *s) {
  int16_t x1, y1;
  uint16_t w, h;
  g.getTextBounds(s, 0, 0, &x1, &y1, &w, &h);
  return (int)w + x1;
}

static void text(Adafruit_GFX &g, const GFXfont *f, int x, int y, const char *s,
                 uint16_t color = BLK) {
  g.setFont(f);
  g.setTextSize(1);
  g.setTextColor(color);
  g.setCursor(x, y);
  g.print(s);
}

// Small 6x8 built-in font; y is the top of the text.
static void tiny(Adafruit_GFX &g, int x, int y, const char *s, uint16_t color = BLK) {
  g.setFont(nullptr);
  g.setTextSize(1);
  g.setTextColor(color);
  g.setCursor(x, y);
  g.print(s);
}

static int tinyWidth(const char *s) { return (int)strlen(s) * 6 - 1; }

static int roundTemp(float t) { return (int)lroundf(t); }

// Big number + degree mark; returns the x after the degree mark.
static int bigTemp(Adafruit_GFX &g, const GFXfont *f, int x, int baseline, int value,
                   int degR, int degT, int capH) {
  char buf[8];
  snprintf(buf, sizeof buf, "%d", value);
  g.setFont(f);
  int w = textWidth(g, buf);
  text(g, f, x, baseline, buf);
  int dx = x + w + degR + 2;
  drawDegree(g, dx, baseline - capH + degR, degR, degT);
  return dx + degR + 1;
}

static void formatClock(char *buf, size_t n, time_t local, bool clock24) {
  struct tm tmv;
  gmtime_r(&local, &tmv);
  if (clock24) {
    snprintf(buf, n, "%02d:%02d", tmv.tm_hour, tmv.tm_min);
  } else {
    int h = tmv.tm_hour % 12;
    if (h == 0) h = 12;
    snprintf(buf, n, "%d:%02d%s", h, tmv.tm_min, tmv.tm_hour < 12 ? "am" : "pm");
  }
}

void drawMainScreen(Adafruit_GFX &g, const ScreenState &s) {
  g.fillScreen(WHT);
  static const WeatherData kEmpty{};
  const WeatherData &w = s.wx ? *s.wx : kEmpty;
  bool haveWx = w.valid;

  // ---- top strip: place + updated time ----
  char buf[48];
  if (s.place && *s.place) {
    char place[22];
    strncpy(place, s.place, sizeof place - 1);
    place[sizeof place - 1] = 0;
    char *comma = strchr(place, ',');
    if (comma) *comma = 0;
    tiny(g, 3, 2, place);
  }
  if (haveWx) {
    char clk[12];
    formatClock(clk, sizeof clk, (time_t)w.fetchedAt + w.utcOffset, s.clock24);
    snprintf(buf, sizeof buf, "%s%s", s.stale ? "! " : "", clk);
    tiny(g, SPLIT_X - 4 - tinyWidth(buf), 2, buf);
  }

  // ---- outdoor (prominent) ----
  if (haveWx) {
    drawWeatherIcon(g, w.code, w.isDay, 4, 14, 44);
    int after = bigTemp(g, &FreeSansBold24pt7b, 54, 50, roundTemp(w.temp), 5, 2, 33);
    // today's high / low stacked to the right of the big number
    int hx = after + 6;
    if (hx < SPLIT_X - 30) {
      snprintf(buf, sizeof buf, "H%d", roundTemp(w.hi[0]));
      tiny(g, hx, 20, buf);
      snprintf(buf, sizeof buf, "L%d", roundTemp(w.lo[0]));
      tiny(g, hx, 31, buf);
      snprintf(buf, sizeof buf, "%d%%", (int)w.pop[0]);
      if (w.pop[0] >= 20) {
        drawDrop(g, hx, 41, 8);
        tiny(g, hx + 8, 42, buf);
      }
    }
    // condition line
    g.setFont(&FreeSans9pt7b);
    snprintf(buf, sizeof buf, "%s", weatherText(w.code));
    text(g, &FreeSans9pt7b, 4, 70, buf);
    int cw = textWidth(g, buf);
    snprintf(buf, sizeof buf, "feels %d", roundTemp(w.feels));
    if (4 + cw + 8 + tinyWidth(buf) < SPLIT_X - 4) tiny(g, SPLIT_X - 4 - tinyWidth(buf), 61, buf);
  } else {
    text(g, &FreeSansBold9pt7b, 6, 40, "No weather yet");
    tiny(g, 6, 52, "Hold MENU 10s for setup");
  }

  g.drawFastHLine(4, 77, SPLIT_X - 10, BLK);

  // ---- indoor (prominent) ----
  drawHouse(g, 8, 86, 24);
  if (s.indoor.ok) {
    float t = s.indoor.tempC;
    if (s.fahrenheit) t = t * 9.0f / 5.0f + 32.0f;
    t += s.indoorOffset;
    int after = bigTemp(g, &FreeSansBold18pt7b, 40, 112, roundTemp(t), 4, 2, 25);
    snprintf(buf, sizeof buf, "%d%%", (int)lroundf(s.indoor.humidity));
    g.setFont(&FreeSansBold9pt7b);
    int hw = textWidth(g, buf);
    int hx = SPLIT_X - 6 - hw;
    if (hx > after + 14) {
      drawDrop(g, hx - 11, 98, 13);
      text(g, &FreeSansBold9pt7b, hx, 111, buf);
    }
    tiny(g, hx > after + 14 ? hx - 11 : after + 4, 84, "INSIDE");
  } else {
    text(g, &FreeSans9pt7b, 40, 106, "No sensor");
  }

  // ---- right column: battery + 5 days ----
  g.drawFastVLine(SPLIT_X - 2, 4, 114, BLK);
  int bx = SPLIT_X + 4;
  drawBattery(g, bx, 2, s.battery.percent, s.battery.present, s.battery.charging);
  if (s.battery.present) {
    snprintf(buf, sizeof buf, "%d%%", (int)lroundf(s.battery.percent));
    tiny(g, bx + 28, 4, buf);
  }

  if (haveWx) {
    const int top = 17, rowH = 21;
    for (int i = 1; i < FORECAST_DAYS; i++) {
      int y = top + (i - 1) * rowH;
      tiny(g, bx, y + 7, kDays[w.wday[i] % 7]);
      drawWeatherIcon(g, w.dcode[i], true, bx + 20, y + 1, 19);
      snprintf(buf, sizeof buf, "%d", roundTemp(w.hi[i]));
      tiny(g, 249 - tinyWidth(buf), y + 2, buf);
      snprintf(buf, sizeof buf, "%d", roundTemp(w.lo[i]));
      tiny(g, 249 - tinyWidth(buf), y + 12, buf);
      if (i < FORECAST_DAYS - 1)
        for (int x = bx; x < 249; x += 3) g.drawPixel(x, y + rowH - 1, BLK);
    }
  }

  // ---- low battery banner ----
  if (s.lowBattery) {
    const char *msg = "LOW BATTERY - CHARGE ME";
    g.fillRect(0, 113, SPLIT_X - 3, 9, BLK);
    tiny(g, (SPLIT_X - 3 - tinyWidth(msg)) / 2, 114, msg, WHT);
  }
}

void drawSetupScreen(Adafruit_GFX &g, const char *apName, const char *staIp, const char *version) {
  g.fillScreen(WHT);
  g.fillRect(0, 0, 250, 24, BLK);
  text(g, &FreeSansBold12pt7b, 6, 19, "SETUP MODE", WHT);
  tiny(g, 249 - tinyWidth(version), 9, version, WHT);
  text(g, &FreeSansBold9pt7b, 4, 44, "1. Join Wi-Fi:");
  text(g, &FreeSans9pt7b, 22, 62, apName);
  text(g, &FreeSansBold9pt7b, 4, 84, "2. Open:");
  text(g, &FreeSans9pt7b, 80, 84, "192.168.4.1");
  char buf[48];
  if (staIp && *staIp) {
    snprintf(buf, sizeof buf, "or http://%s on home Wi-Fi", staIp);
    tiny(g, 22, 92, buf);
  }
  tiny(g, 4, 103, "Press Save on the page to finish.");
  tiny(g, 4, 113, "Stays awake until saved.");
}

void drawMessage(Adafruit_GFX &g, const char *title, const char *line1, const char *line2) {
  g.fillScreen(WHT);
  g.setFont(&FreeSansBold12pt7b);
  int tw = textWidth(g, title);
  text(g, &FreeSansBold12pt7b, (250 - tw) / 2, 48, title);
  if (line1) {
    g.setFont(&FreeSans9pt7b);
    int w1 = textWidth(g, line1);
    text(g, &FreeSans9pt7b, (250 - w1) / 2, 76, line1);
  }
  if (line2) {
    g.setFont(&FreeSans9pt7b);
    int w2 = textWidth(g, line2);
    text(g, &FreeSans9pt7b, (250 - w2) / 2, 98, line2);
  }
}

void drawChargeScreen(Adafruit_GFX &g, const BatteryReading &b) {
  g.fillScreen(WHT);
  // big empty battery
  g.fillRect(70, 22, 100, 50, BLK);
  g.fillRect(74, 26, 92, 42, WHT);
  g.fillRect(170, 37, 8, 20, BLK);
  g.fillRect(78, 30, 6, 34, BLK);
  text(g, &FreeSansBold12pt7b, 52, 98, "Please charge");
  char buf[32];
  snprintf(buf, sizeof buf, "Battery %d%% - updates paused", (int)lroundf(b.percent));
  tiny(g, (250 - tinyWidth(buf)) / 2, 108, buf);
}
