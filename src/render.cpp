#include "render.h"
#include <math.h>
#include <stdio.h>

static const uint32_t WHITE = 0xF4F7FB, SOFT = 0xB9C6D8, GOLD = 0xFFC83D, CLOUD = 0xE6ECF4,
                      CLOUD_DARK = 0x8E9BB0, RAIN = 0x6FB6FF, SNOW = 0xFFFFFF;

enum Kind { CLEAR, PARTLY, CLOUDY, FOG, RAINY, SNOWY, STORM };

static Kind kindOf(int c) {
  if (c == 0) return CLEAR;
  if (c <= 2) return PARTLY;
  if (c == 3) return CLOUDY;
  if (c == 45 || c == 48) return FOG;
  if ((c >= 51 && c <= 67) || (c >= 80 && c <= 82)) return RAINY;
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return SNOWY;
  if (c >= 95) return STORM;
  return CLOUDY;
}

static void theme(const Weather* w, uint32_t& top, uint32_t& bot) {
  bool day = !w || !w->valid || w->isDay;
  Kind k = (w && w->valid) ? kindOf(w->code) : CLEAR;
  switch (k) {
    case CLEAR: case PARTLY:  top = day ? 0x1E5BA8 : 0x0A1030; bot = day ? 0x0B2447 : 0x02040C; break;
    case CLOUDY: case FOG:    top = day ? 0x4A5668 : 0x151A26; bot = day ? 0x1F2733 : 0x07090E; break;
    case RAINY:               top = day ? 0x2F4560 : 0x111A2A; bot = day ? 0x121C2C : 0x05080F; break;
    case SNOWY:               top = day ? 0x5F7390 : 0x1A2436; bot = day ? 0x27354A : 0x080C14; break;
    case STORM:               top = day ? 0x3B2F5C : 0x160F2A; bot = day ? 0x150F29 : 0x07040F; break;
  }
}

// ---- icons -------------------------------------------------------------------------------------
static void cloud(Canvas& c, float cx, float cy, float s, uint32_t col) {
  c.capsule(cx - 30 * s, cy + 14 * s, cx + 30 * s, cy + 14 * s, 16 * s, col);
  c.circle(cx - 14 * s, cy + 0 * s, 19 * s, col);
  c.circle(cx + 8 * s, cy - 10 * s, 26 * s, col);
}

static void sun(Canvas& c, float cx, float cy, float s) {
  c.circle(cx, cy, 34 * s, GOLD, 0.18f);
  c.circle(cx, cy, 22 * s, GOLD);
  for (int i = 0; i < 8; i++) {
    float a = i * 3.14159265f / 4;
    c.capsule(cx + cosf(a) * 32 * s, cy + sinf(a) * 32 * s, cx + cosf(a) * 42 * s, cy + sinf(a) * 42 * s,
              3.2f * s, GOLD);
  }
}

static void moon(Canvas& c, float cx, float cy, float s) {
  c.crescent(cx, cy, 30 * s, 14 * s, -9 * s, 25 * s, 0xFFF1B8);
}

static void drops(Canvas& c, float cx, float cy, float s, bool heavy) {
  int n = heavy ? 4 : 3;
  for (int i = 0; i < n; i++) {
    float x = cx + (i - (n - 1) / 2.f) * 18 * s, y = cy + 34 * s + (i % 2) * 6 * s;
    c.capsule(x, y, x - 5 * s, y + 14 * s, 3.2f * s, RAIN);
  }
}

static void flakes(Canvas& c, float cx, float cy, float s) {
  for (int i = 0; i < 3; i++) {
    float x = cx + (i - 1) * 20 * s, y = cy + 38 * s + (i % 2) * 8 * s;
    c.circle(x, y, 4.2f * s, SNOW);
  }
}

static void bolt(Canvas& c, float cx, float cy, float s) {
  uint32_t y = 0xFFD84A;
  c.triangle(cx + 4 * s, cy + 22 * s, cx - 10 * s, cy + 46 * s, cx + 2 * s, cy + 46 * s, y);
  c.triangle(cx + 2 * s, cy + 40 * s, cx + 14 * s, cy + 40 * s, cx - 4 * s, cy + 66 * s, y);
  c.triangle(cx - 4 * s, cy + 46 * s, cx + 12 * s, cy + 40 * s, cx + 2 * s, cy + 40 * s, y);
}

static void icon(Canvas& c, float cx, float cy, float size, int code, bool day) {
  float s = size / 110.f;
  Kind k = kindOf(code);
  {
    switch (k) {
      case CLEAR:  if (day) sun(c, cx, cy, s * 1.25f); else moon(c, cx, cy, s * 1.3f); break;
      case PARTLY:
        if (day) sun(c, cx - 20 * s, cy - 18 * s, s * 0.95f); else moon(c, cx - 20 * s, cy - 18 * s, s);
        cloud(c, cx + 8 * s, cy + 14 * s, s * 0.95f, CLOUD);
        break;
      case CLOUDY:
        cloud(c, cx - 14 * s, cy - 14 * s, s * 0.72f, CLOUD_DARK);
        cloud(c, cx + 4 * s, cy + 6 * s, s * 0.95f, CLOUD);
        break;
      case FOG:
        cloud(c, cx, cy - 14 * s, s * 0.85f, CLOUD_DARK);
        for (int i = 0; i < 3; i++) {
          float y = cy + 24 * s + i * 13 * s, o = (i % 2) * 10 * s;
          c.capsule(cx - 36 * s + o, y, cx + 30 * s + o, y, 3.6f * s, CLOUD, 0.9f);
        }
        break;
      case RAINY:
        cloud(c, cx, cy - 14 * s, s * 0.9f, CLOUD);
        drops(c, cx, cy - 14 * s, s * 0.9f, code == 65 || code == 82);
        break;
      case SNOWY:
        cloud(c, cx, cy - 14 * s, s * 0.9f, CLOUD);
        flakes(c, cx, cy - 14 * s, s * 0.9f);
        break;
      case STORM:
        cloud(c, cx, cy - 18 * s, s * 0.9f, CLOUD_DARK);
        bolt(c, cx, cy - 18 * s, s * 0.9f);
        break;
    }
  }
}

// ---- layout ------------------------------------------------------------------------------------
static const char* DAYS[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
static const char* MONTHS[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};

static void bigDigits(Canvas& c, int x, int y, int dw, int dh, int t, int gap, const char* s, uint32_t on,
                      uint32_t ghost, int* endX = nullptr) {
  for (; *s; s++) {
    c.digit(x, y, dw, dh, t, *s, on, ghost);
    x += dw + gap;
  }
  if (endX) *endX = x - gap;
}

void renderClock(Canvas& c, const RenderState& s) {
  const Weather* w = s.weather;
  uint32_t top, bot;
  theme(w, top, bot);
  c.gradient(top, bot);
  uint32_t ghost = Canvas::mix(bot, WHITE, 0.07f);

  // header: city (left) + date (right)
  char buf[64];
  if (w && w->hasLocation) c.text(48, 40, w->city, 4, SOFT);
  if (s.hasTime) {
    snprintf(buf, sizeof buf, "%s %d %s", DAYS[s.wday % 7], s.mday, MONTHS[s.mon % 12]);
    c.text(c.w - 48 - Canvas::textWidth(buf, 4), 40, buf, 4, SOFT);
  }

  // clock
  const int DW = 170, DH = 290, T = 36, G = 26, CW = 40, Y = 90;
  int total = 4 * DW + CW + 4 * G;
  int x = (c.w - total) / 2;
  if (s.hasTime) {
    char hh[3], mm[3];
    snprintf(hh, sizeof hh, "%02d", s.hour);
    snprintf(mm, sizeof mm, "%02d", s.min);
    bigDigits(c, x, Y, DW, DH, T, G, hh, WHITE, ghost);
    int cx = x + 2 * (DW + G) + CW / 2;
    bool on = (s.sec % 2) == 0;
    c.circle(cx, Y + DH * 0.33f, T * 0.5f, WHITE, on ? 1.f : 0.25f);
    c.circle(cx, Y + DH * 0.67f, T * 0.5f, WHITE, on ? 1.f : 0.25f);
    bigDigits(c, x + 2 * (DW + G) + CW + G, Y, DW, DH, T, G, mm, WHITE, ghost);
    // seconds progress line
    float f = (s.sec + 0.0f) / 59.f;
    c.capsule(x + 4, Y + DH + 34, x + total - 4, Y + DH + 34, 3, WHITE, 0.12f);
    if (s.sec > 0) c.capsule(x + 4, Y + DH + 34, x + 4 + (total - 8) * f, Y + DH + 34, 3, GOLD, 0.9f);
  } else {
    const char* m = "SYNCING TIME";
    c.text((c.w - Canvas::textWidth(m, 6)) / 2, Y + DH / 2 - 21, m, 6, SOFT);
  }

  // bottom panel
  const int PY = 436;
  c.rect(48, PY - 22, c.w - 96, 2, WHITE, 0.10f);
  if (s.status) {
    c.text(48, PY + 40, s.status, 5, SOFT);
    return;
  }
  if (!w || !w->valid) {
    c.text(48, PY + 40, "LOADING WEATHER...", 5, SOFT);
    return;
  }

  icon(c, 140, PY + 70, 140, w->code, w->isDay);

  // temperature
  char t[8];
  snprintf(t, sizeof t, "%d", (int)lroundf(w->temp));
  int tx = 250, ty = PY + 22, tdw = 60, tdh = 108, tt = 14;
  for (const char* p = t; *p; p++) {
    if (*p == '-') {
      c.capsule(tx + tt / 2, ty + tdh / 2, tx + 38, ty + tdh / 2, tt / 2, WHITE);
      tx += 38 + tt / 2 + 14;
      continue;
    }
    c.digit(tx, ty, tdw, tdh, tt, *p, WHITE, 0);
    tx += tdw + 16;
  }
  c.ring(tx + 8, ty + 12, 9, 5, WHITE);
  c.text(tx + 26, ty + 2, s.imperial ? "F" : "C", 8, WHITE);

  // description + details
  const char* d = weatherLabel(w->code);
  const int TX = 620;
  int avail = c.w - 48 - TX;
  int sc = 6;
  while (sc > 2 && Canvas::textWidth(d, sc) > avail) sc--;
  c.text(TX, PY + 8, d, sc, WHITE);
  snprintf(buf, sizeof buf, "FEELS LIKE %d", (int)lroundf(w->feels));
  c.text(TX, PY + 66, buf, 3, SOFT);
  snprintf(buf, sizeof buf, "HUMIDITY %d%%", w->humidity);
  c.text(TX, PY + 96, buf, 3, SOFT);
  snprintf(buf, sizeof buf, "WIND %d %s", (int)lroundf(w->wind), s.imperial ? "MPH" : "KM/H");
  c.text(TX, PY + 126, buf, 3, SOFT);
}
