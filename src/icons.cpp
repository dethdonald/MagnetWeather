#include "icons.h"
#include <math.h>
#include "icon_bitmaps.h"

static const uint16_t BLK = 1, WHT = 0;

enum IconKind { I_CLEAR, I_PARTLY, I_CLOUDY, I_FOG, I_DRIZZLE, I_RAIN, I_FREEZE, I_SNOW, I_STORM };

static IconKind kindFor(int c) {
  if (c == 0 || c == 1) return I_CLEAR;
  if (c == 2) return I_PARTLY;
  if (c == 3) return I_CLOUDY;
  if (c == 45 || c == 48) return I_FOG;
  if (c >= 51 && c <= 55) return I_DRIZZLE;
  if (c == 56 || c == 57 || c == 66 || c == 67) return I_FREEZE;
  if ((c >= 61 && c <= 65) || (c >= 80 && c <= 82)) return I_RAIN;
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return I_SNOW;
  if (c >= 95) return I_STORM;
  return I_CLOUDY;
}

static void thickLine(Adafruit_GFX &g, float x0, float y0, float x1, float y1, int t) {
  for (int dx = 0; dx < t; dx++)
    for (int dy = 0; dy < t; dy++)
      g.drawLine(lroundf(x0) + dx, lroundf(y0) + dy, lroundf(x1) + dx, lroundf(y1) + dy, BLK);
}

static void sun(Adafruit_GFX &g, float cx, float cy, float r, bool rays = true) {
  int t = r > 12 ? 2 : 1;
  g.fillCircle(cx, cy, r * 0.55f, BLK);
  if (r > 8) g.fillCircle(cx, cy, r * 0.55f - t - 1, WHT);
  if (!rays) return;
  for (int i = 0; i < 8; i++) {
    float a = i * M_PI / 4;
    thickLine(g, cx + cosf(a) * r * 0.72f, cy + sinf(a) * r * 0.72f,
              cx + cosf(a) * r, cy + sinf(a) * r, t);
  }
}

static void moon(Adafruit_GFX &g, float cx, float cy, float r) {
  g.fillCircle(cx, cy, r * 0.6f, BLK);
  g.fillCircle(cx + r * 0.32f, cy - r * 0.22f, r * 0.5f, WHT);
}

// Outlined cloud filling the box (x, y, w, h).
static void cloud(Adafruit_GFX &g, float x, float y, float w, float h, bool filled = false) {
  int t = h > 16 ? 2 : 1;
  for (int pass = 0; pass < 2; pass++) {
    uint16_t c = pass == 0 ? BLK : WHT;
    float s = pass == 0 ? 0 : t;
    if (pass == 1 && filled) break;
    g.fillCircle(x + w * 0.30f, y + h * 0.62f, h * 0.30f - s, c);
    g.fillCircle(x + w * 0.52f, y + h * 0.45f, h * 0.42f - s, c);
    g.fillCircle(x + w * 0.76f, y + h * 0.64f, h * 0.28f - s, c);
    g.fillRoundRect(x + w * 0.14f + s, y + h * 0.60f, w * 0.74f - 2 * s, h * 0.32f - s,
                    h * 0.14f, c);
  }
}

static void flake(Adafruit_GFX &g, int cx, int cy, int r) {
  g.drawLine(cx - r, cy, cx + r, cy, BLK);
  g.drawLine(cx, cy - r, cx, cy + r, BLK);
  g.drawLine(cx - r + 1, cy - r + 1, cx + r - 1, cy + r - 1, BLK);
  g.drawLine(cx - r + 1, cy + r - 1, cx + r - 1, cy - r + 1, BLK);
}

// Hand-drawn bitmaps from assets/icons/ (44 px and 20 px)
static const uint8_t *bitmapFor(IconKind k, bool day, int s) {
  bool big = s == 44;
  switch (k) {
    case I_CLEAR:   return big ? (day ? ICON_CLEAR_DAY_44 : ICON_CLEAR_NIGHT_44) : ICON_CLEAR_DAY_20;
    case I_PARTLY:  return big ? (day ? ICON_PARTLY_DAY_44 : ICON_PARTLY_NIGHT_44) : ICON_PARTLY_DAY_20;
    case I_CLOUDY:  return big ? ICON_CLOUDY_44 : ICON_CLOUDY_20;
    case I_FOG:     return big ? ICON_FOG_44 : ICON_FOG_20;
    case I_DRIZZLE: return big ? ICON_DRIZZLE_44 : ICON_DRIZZLE_20;
    case I_RAIN:    return big ? ICON_RAIN_44 : ICON_RAIN_20;
    case I_FREEZE:  return big ? ICON_FREEZING_44 : ICON_FREEZING_20;
    case I_SNOW:    return big ? ICON_SNOW_44 : ICON_SNOW_20;
    case I_STORM:   return big ? ICON_STORM_44 : ICON_STORM_20;
  }
  return nullptr;
}

void drawWeatherIcon(Adafruit_GFX &g, int code, bool day, int x, int y, int s) {
  IconKind k = kindFor(code);
  if (s == 44 || s == 20) {
    const uint8_t *bmp = bitmapFor(k, day, s);
    if (bmp) {
      g.drawBitmap(x, y, bmp, s, s, BLK);
      return;
    }
  }
  // Fallback for other sizes: simple drawn icons
  float S = s;
  int t = s >= 30 ? 2 : 1;
  switch (k) {
    case I_CLEAR:
      if (day) sun(g, x + S / 2, y + S / 2, S * 0.48f);
      else moon(g, x + S / 2, y + S / 2, S * 0.75f);
      return;
    case I_PARTLY:
      if (day) sun(g, x + S * 0.64f, y + S * 0.34f, S * 0.34f);
      else moon(g, x + S * 0.66f, y + S * 0.34f, S * 0.5f);
      cloud(g, x, y + S * 0.22f, S * 0.86f, S * 0.62f);
      return;
    case I_CLOUDY:
      cloud(g, x + S * 0.18f, y + S * 0.08f, S * 0.78f, S * 0.5f);
      cloud(g, x, y + S * 0.26f, S, S * 0.66f);
      return;
    case I_FOG:
      cloud(g, x + S * 0.08f, y, S * 0.84f, S * 0.56f);
      for (int i = 0; i < 3; i++)
        g.fillRect(x + S * (0.08f + 0.06f * (i % 2)), y + S * (0.66f + 0.13f * i),
                   S * 0.78f, t, BLK);
      return;
    default: break;
  }
  // Precipitation types: cloud on top, symbols below
  cloud(g, x, y, S, S * 0.62f, k == I_STORM);
  float top = y + S * 0.66f, bot = y + S * 0.98f;
  if (k == I_RAIN || k == I_DRIZZLE || k == I_FREEZE) {
    int n = k == I_DRIZZLE ? 3 : 4;
    for (int i = 0; i < n; i++) {
      float cx = x + S * (0.22f + 0.6f * i / (n - 1));
      if (k == I_DRIZZLE) {
        g.fillCircle(cx, top + S * 0.12f + (i % 2) * S * 0.1f, t, BLK);
      } else if (k == I_FREEZE && i % 2) {
        flake(g, cx, top + S * 0.16f, S * 0.07f + 1);
      } else {
        thickLine(g, cx + S * 0.05f, top, cx - S * 0.05f, bot - (i % 2) * S * 0.08f, t);
      }
    }
  } else if (k == I_SNOW) {
    for (int i = 0; i < 3; i++) {
      float cx = x + S * (0.24f + 0.26f * i);
      flake(g, cx, top + S * (0.12f + (i % 2) * 0.12f), S * 0.08f + 1);
    }
  } else if (k == I_STORM) {
    float cx = x + S * 0.52f;
    g.fillTriangle(cx + S * 0.08f, top - S * 0.04f, cx - S * 0.12f, top + S * 0.2f,
                   cx + S * 0.02f, top + S * 0.2f, WHT);
    g.fillTriangle(cx + S * 0.10f, top - S * 0.06f, cx - S * 0.14f, top + S * 0.2f,
                   cx + S * 0.03f, top + S * 0.2f, BLK);
    g.fillTriangle(cx - S * 0.02f, top + S * 0.14f, cx + S * 0.14f, top + S * 0.14f,
                   cx - S * 0.10f, bot, BLK);
  }
}

// Hand-drawn house from assets/graphics/ (size is fixed by the bitmap)
void drawHouse(Adafruit_GFX &g, int x, int y, int) {
  g.drawBitmap(x, y, GFX_HOUSE, GFX_HOUSE_W, GFX_HOUSE_H, BLK);
}

void drawHouseOrHoliday(Adafruit_GFX &g, int x, int y, const char *holidayId) {
  if (holidayId) {
    for (const HolidayIcon *h = HOLIDAY_ICONS; h->id; h++) {
      if (!strcmp(h->id, holidayId)) {
        g.drawBitmap(x, y, h->bmp, 30, 30, BLK);
        return;
      }
    }
  }
  drawHouse(g, x, y, 30);
}

void drawDrop(Adafruit_GFX &g, int x, int y, int h) {
  int r = h * 0.32f;
  g.fillCircle(x + r, y + h - r - 1, r, BLK);
  g.fillTriangle(x + r, y, x, y + h - r - 1, x + 2 * r, y + h - r - 1, BLK);
}

void drawBattery(Adafruit_GFX &g, int x, int y, float pct, bool present, bool charging) {
  const int w = 22, h = 11;
  g.drawRect(x, y, w, h, BLK);
  g.fillRect(x + w, y + 3, 2, h - 6, BLK);
  if (!present) {
    g.setFont(nullptr);
    g.setTextSize(1);
    g.setTextColor(BLK);
    g.setCursor(x + 8, y + 2);
    g.print('?');
    return;
  }
  int fill = (int)lroundf((w - 4) * constrain(pct, 0.0f, 100.0f) / 100.0f);
  if (pct > 0 && fill < 1) fill = 1;
  g.fillRect(x + 2, y + 2, fill, h - 4, BLK);
  if (charging) {  // lightning bolt knocked out of the fill
    int cx = x + w / 2;
    g.fillTriangle(cx + 2, y + 1, cx - 3, y + 6, cx, y + 6, WHT);
    g.fillTriangle(cx, y + 5, cx + 3, y + 5, cx - 2, y + h - 1, WHT);
  }
}

void drawDegree(Adafruit_GFX &g, int x, int y, int r, int thick) {
  g.fillCircle(x, y, r, BLK);
  g.fillCircle(x, y, r - thick, WHT);
}
