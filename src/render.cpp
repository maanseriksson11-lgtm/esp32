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
static const char* DAYS[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
static const char* MONTHS[] = {"January", "February", "March", "April", "May", "June", "July", "August",
                               "September", "October", "November", "December"};

static int centerX(Canvas& c, Font* f, const char* s, float em, float track = 0) {
  return (c.w - Canvas::ttfWidth(f, s, em, track)) / 2;
}

void renderClock(Canvas& c, const RenderState& s) {
  const Weather* w = s.weather;
  Font* bold = fontBold();
  Font* med = fontMedium();
  uint32_t top, bot;
  theme(w, top, bot);
  c.gradient(top, bot);
  char buf[96];

  // date, centred like a phone lock screen
  if (s.hasTime) {
    snprintf(buf, sizeof buf, "%s %d %s", DAYS[s.wday % 7], s.mday, MONTHS[s.mon % 12]);
    c.ttf(med, centerX(c, med, buf, 40), 30, buf, 40, SOFT);
  }

  // time: tabular digit cells so nothing jitters when the digits change
  const float EM = 300;
  float cell = 0;
  for (char d = '0'; d <= '9'; d++) cell = fmaxf(cell, Canvas::advance(bold, d, EM));
  cell -= EM * 0.04f;
  float colonW = EM * 0.30f;
  float total = 4 * cell + colonW;
  float x = (c.w - total) / 2;
  const int Y = 112;
  float capH = Canvas::capHeight(bold, EM);
  if (s.hasTime) {
    char t[5] = {char('0' + s.hour / 10), char('0' + s.hour % 10), char('0' + s.min / 10), char('0' + s.min % 10), 0};
    for (int i = 0; i < 4; i++) {
      float px = x + (i < 2 ? i * cell : 2 * cell + colonW + (i - 2) * cell);
      char ch[2] = {t[i], 0};
      float adv = Canvas::advance(bold, ch[0], EM);
      c.ttf(bold, (int)(px + (cell - adv) / 2 + EM * 0.02f), Y, ch, EM, WHITE);
    }
    float cx = x + 2 * cell + colonW / 2, r = EM * 0.045f;
    bool on = (s.sec % 2) == 0;
    c.circle(cx, Y + capH * 0.30f, r, WHITE, on ? 1.f : 0.3f);
    c.circle(cx, Y + capH * 0.70f, r, WHITE, on ? 1.f : 0.3f);
  } else {
    const char* m = "Syncing time...";
    c.ttf(med, centerX(c, med, m, 70), Y + (int)capH / 2 - 25, m, 70, SOFT);
  }

  // bottom panel
  const int PY = 405;
  if (s.status) {
    c.ttf(med, centerX(c, med, s.status, 44), PY + 60, s.status, 44, SOFT);
    return;
  }
  if (!w || !w->valid) {
    const char* m = "Loading weather...";
    c.ttf(med, centerX(c, med, m, 44), PY + 60, m, 44, SOFT);
    return;
  }

  // left: icon + temperature
  icon(c, 130, PY + 85, 150, w->code, w->isDay);
  char tmp[16];
  snprintf(tmp, sizeof tmp, "%d\xC2\xB0", (int)lroundf(w->temp));
  c.ttf(bold, 235, PY + 38, tmp, 140, WHITE, 1.f, -0.03f);

  // right: city, condition, details
  int tx = 570;
  if (w->hasLocation && w->city[0]) c.ttf(med, tx, PY + 0, w->city, 32, SOFT);
  c.ttf(bold, tx, PY + 48, weatherLabel(w->code), 50, WHITE);
  snprintf(buf, sizeof buf, "Feels like %d\xC2\xB0", (int)lroundf(w->feels));
  c.ttf(med, tx, PY + 112, buf, 28, SOFT);
  snprintf(buf, sizeof buf, "Humidity %d%%  \xC2\xB7  Wind %d %s", w->humidity, (int)lroundf(w->wind),
           s.imperial ? "mph" : "km/h");
  c.ttf(med, tx, PY + 148, buf, 28, SOFT);
}
