#include "render.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

// Minimalist dark "bento" layout: near-black page, flat tiles, one accent colour that follows the weather.
static const uint32_t WHITE = 0xFFFFFF, GREY = 0xA7A7A7, DIM = 0x6A6A6A, PAGE = 0x121212, TILE = 0x1B1B1B;
static const uint32_t GOLD = 0xFFC83D, CLOUD = 0xE6ECF4, CLOUD_DARK = 0x8E9BB0, RAIN = 0x6FB6FF, SNOW = 0xFFFFFF;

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

// One accent colour per weather type (day / night). It tints the page header and the weather tile.
static uint32_t accentFor(Kind k, bool day) {
  switch (k) {
    case CLEAR:  return day ? 0xFFB300 : 0x7C8CFF;
    case PARTLY: return day ? 0x2FA4FF : 0x6A7FE8;
    case CLOUDY: return day ? 0x8FB0D8 : 0x5F7DA8;
    case FOG:    return day ? 0xB4C6D6 : 0x6F88A0;
    case RAINY:  return day ? 0x1E88FF : 0x2D6BE0;
    case SNOWY:  return day ? 0x8AD4FF : 0x5FA8E8;
    case STORM:  return day ? 0xA855FF : 0x8A3FE0;
  }
  return 0xFFFFFF;
}

// The accent eases towards its target so weather changes fade instead of jumping.
static float curAcc[3];
static bool haveCur = false, settled = true;
bool skySettled() { return settled; }
static void unpack(uint32_t c, float* o) { o[0] = (c >> 16) & 255; o[1] = (c >> 8) & 255; o[2] = c & 255; }
static uint32_t packf(const float* o) { return ((uint32_t)(o[0] + 0.5f) << 16) | ((uint32_t)(o[1] + 0.5f) << 8) | (uint32_t)(o[2] + 0.5f); }

static void easeAccent(uint32_t target, bool snap) {
  float t[3];
  unpack(target, t);
  if (snap || !haveCur) { for (int i = 0; i < 3; i++) curAcc[i] = t[i]; haveCur = true; settled = true; return; }
  float maxd = 0;
  for (int i = 0; i < 3; i++) { curAcc[i] += (t[i] - curAcc[i]) * 0.3f; maxd = fmaxf(maxd, fabsf(t[i] - curAcc[i])); }
  settled = maxd < 1.5f;
  if (settled) for (int i = 0; i < 3; i++) curAcc[i] = t[i];
}

static double julian(int y, int m, int d, double hour) {
  if (m <= 2) { y--; m += 12; }
  int A = y / 100, B = 2 - A + A / 4;
  return floor(365.25 * (y + 4716)) + floor(30.6001 * (m + 1)) + d + B - 1524.5 + hour / 24.0;
}

static float moonPhase(const RenderState& s) {  // 0 = new, 0.5 = full
  double age = fmod(julian(s.year, s.mon + 1, s.mday, s.hour + s.min / 60.0) - 2451550.26, 29.530588853);
  if (age < 0) age += 29.530588853;
  return (float)(age / 29.530588853);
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

static const float PI_F = 3.14159265f;

// Moon disc with the real phase (0 = new, 0.5 = full); the dark side keeps a faint earthshine.
static void moon(Canvas& c, float x, float y, float s, float phase) {
  const float R = 30 * s;
  float ct = cosf(2 * PI_F * phase);
  bool waxing = phase < 0.5f;
  for (int py = (int)(y - R - 2); py <= (int)(y + R + 2); py++)
    for (int px = (int)(x - R - 2); px <= (int)(x + R + 2); px++) {
      float dx = px + 0.5f - x, dy = py + 0.5f - y;
      float disc = fminf(fmaxf(R - sqrtf(dx * dx + dy * dy) + 0.5f, 0.f), 1.f);
      if (disc <= 0) continue;
      float ny = dy / R, nx = dx / R;
      float xt = ct * sqrtf(fmaxf(1 - ny * ny, 0.f));
      float edge = waxing ? (nx - xt) : (-nx - xt);
      float lit = fminf(fmaxf(edge * R * 0.5f + 0.5f, 0.f), 1.f);
      c.blend(px, py, Canvas::mix(0x6F7FA8, 0xFFF3C4, lit), disc * (0.22f + 0.78f * lit));
    }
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

static void icon(Canvas& c, float cx, float cy, float size, int code, bool day, float phase) {
  float s = size / 110.f;
  Kind k = kindOf(code);
  {
    switch (k) {
      case CLEAR:  if (day) sun(c, cx, cy, s * 1.25f); else moon(c, cx, cy, s * 1.3f, phase); break;
      case PARTLY:
        if (day) sun(c, cx - 20 * s, cy - 18 * s, s * 0.95f); else moon(c, cx - 20 * s, cy - 18 * s, s, phase);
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
static const char* DAYS3[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
static const char* MONTHS[] = {"January", "February", "March", "April", "May", "June", "July", "August",
                               "September", "October", "November", "December"};
static const char* MONTHS3[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

static const int TILE_R = 28;
static const int PAD = 32;

// A raised tile: soft glow behind it, a slightly lighter top edge fading to the base colour, thin highlight rim.
static void glowBehind(Canvas& c, const Rect& r, uint32_t col, float strength) {
  c.glow((float)r.x, (float)r.y, (float)r.w, (float)r.h, TILE_R, 34, col, strength);
}
static void tile(Canvas& c, const Rect& r, uint32_t base, uint32_t rim) {
  c.roundRectV((float)r.x, (float)r.y, (float)r.w, (float)r.h, TILE_R, Canvas::mix(base, 0xFFFFFF, 0.06f), Canvas::mix(base, 0x000000, 0.18f));
  c.roundRectStroke(r.x + 0.5f, r.y + 0.5f, r.w - 1.f, r.h - 1.f, TILE_R, 1.6f, rim, 0.55f);
}

// Draws text whose capitals start at y, wrapping on spaces when wider than maxw.
static void wrapped(Canvas& c, Font* f, int x, int y, int maxw, const char* text, float em, uint32_t col, int lineH) {
  char line[96];
  const char* p = text;
  while (*p) {
    int len = (int)strlen(p), cut = len;
    while (cut > 0) {
      snprintf(line, sizeof line, "%.*s", cut, p);
      if (Canvas::ttfWidth(f, line, em) <= maxw) break;
      do cut--; while (cut > 0 && p[cut] != ' ');
    }
    if (cut <= 0) cut = len;
    snprintf(line, sizeof line, "%.*s", cut, p);
    c.ttf(f, x, y, line, em, col);
    y += lineH;
    p += cut;
    while (*p == ' ') p++;
  }
}

static void fmtMinutes(char* out, size_t n, int m) {
  if (m < 0) snprintf(out, n, "--:--");
  else snprintf(out, n, "%02d:%02d", m / 60, m % 60);
}

// Time geometry shared by the base and time layers.
struct TimeGeom { float em, cell, colonW, x0; };
static TimeGeom timeGeom(Canvas& c) {
  Font* bold = fontBold();
  auto measure = [&](float em, float& cell, float& colonW) {
    cell = 0;
    for (char d = '0'; d <= '9'; d++) cell = fmaxf(cell, Canvas::advance(bold, d, em));
    cell -= em * 0.08f;
    colonW = em * 0.24f;
    return 4 * cell + colonW;
  };
  float cell, colonW;
  float w100 = measure(100, cell, colonW);
  float em = 100 * (TILE_TIME.w - 2 * PAD) / w100;
  if (em > 250) em = 250;
  TimeGeom g;
  g.em = em;
  measure(em, g.cell, g.colonW);
  g.x0 = TILE_TIME.x + PAD - em * 0.05f;  // optical alignment with the city label
  (void)c;
  return g;
}

void renderBase(Canvas& c, const RenderState& s) {
  const Weather* w = s.weather;
  Font* bold = fontBold();
  Font* med = fontMedium();
  bool valid = w && w->valid;
  bool day = !valid || w->isDay;
  Kind k = valid ? kindOf(w->code) : CLEAR;
  easeAccent(accentFor(k, day), s.snapSky);
  uint32_t acc = packf(curAcc);
  char buf[96];

  // page: near-black, with a faint wash of the accent colour at the top
  uint32_t cols[3] = {Canvas::mix(PAGE, acc, 0.26f), PAGE, 0x0E0E0E};
  float pos[3] = {0.f, 0.55f, 1.f};
  c.gradientStops(cols, pos, 3);

  // ---- raised tiles: glows first (so they sit behind everything), then the tile bodies
  const int RY = 384, RH = 184, TW = (960 - 3 * 16) / 4;
  Rect stats[4];
  for (int i = 0; i < 4; i++) stats[i] = Rect{32 + i * (TW + 16), RY, TW, RH};
  // every tile gets its own vivid colour: glow behind it, a thin coloured rim, and a matching label
  const uint32_t HUE[4] = {0xFF6B4A, 0x2FC4FF, 0x35E08F, 0xFFB020};  // feels like, humidity, wind, sun
  glowBehind(c, TILE_TIME, acc, 0.30f);
  glowBehind(c, TILE_WEATHER, acc, 0.55f);
  for (int i = 0; i < 4; i++) glowBehind(c, stats[i], HUE[i], 0.30f);
  tile(c, TILE_TIME, TILE, acc);
  tile(c, TILE_WEATHER, Canvas::mix(TILE, acc, 0.34f), acc);
  for (int i = 0; i < 4; i++) tile(c, stats[i], TILE, HUE[i]);

  // ---- time tile: city + date on top, big time, progress bar (drawn by renderTime)
  int tx = TILE_TIME.x + PAD, ty = TILE_TIME.y + 28;
  int cityW = 0;
  if (valid && w->hasLocation && w->city[0]) {
    c.circle(tx + 6, ty + 12, 6, acc);
    cityW = c.ttf(bold, tx + 24, ty, w->city, 26, WHITE) + 24;
  }
  if (s.hasTime) {
    snprintf(buf, sizeof buf, "%s %d %s", DAYS[s.wday % 7], s.mday, MONTHS[s.mon % 12]);
    int dw = Canvas::ttfWidth(med, buf, 24);
    if (cityW + dw + 40 > TILE_TIME.w - 2 * PAD) {
      snprintf(buf, sizeof buf, "%s %d %s", DAYS3[s.wday % 7], s.mday, MONTHS3[s.mon % 12]);
      dw = Canvas::ttfWidth(med, buf, 24);
    }
    c.ttf(med, TILE_TIME.x + TILE_TIME.w - PAD - dw, ty + 2, buf, 24, GREY);
  } else {
    c.ttf(bold, tx, TILE_TIME.y + 130, "Syncing time...", 54, GREY);
  }

  // ---- weather tile content
  const int wx = TILE_WEATHER.x + 28, wy = TILE_WEATHER.y + 28, ww = TILE_WEATHER.w - 56;
  if (s.status) {
    c.ttf(bold, wx, wy, "Offline", 30, WHITE);
    wrapped(c, med, wx, wy + 56, ww, s.status, 26, GREY, 38);
  } else if (!valid) {
    c.ttf(bold, wx, wy, "Weather", 30, WHITE);
    wrapped(c, med, wx, wy + 56, ww, "Loading...", 26, GREY, 38);
  } else {
    c.ttf(bold, wx, wy, weatherLabel(w->code), 30, WHITE);
    icon(c, TILE_WEATHER.x + TILE_WEATHER.w - 112, TILE_WEATHER.y + 128, 112, w->code, w->isDay, moonPhase(s));
    snprintf(buf, sizeof buf, "%d\xC2\xB0", (int)lroundf(w->temp));
    float em = 120;
    c.ttf(bold, wx - 4, TILE_WEATHER.y + TILE_WEATHER.h - 30 - (int)Canvas::capHeight(bold, em), buf, em, WHITE, 1.f, -0.03f);
  }

  // ---- stat tiles
  for (int i = 0; i < 4; i++) {
    const Rect& r = stats[i];
    const char* label = i == 0 ? "FEELS LIKE" : (i == 1 ? "HUMIDITY" : (i == 2 ? "WIND" : "SUN"));
    c.ttf(bold, r.x + 24, r.y + 26, label, 18, HUE[i], 1.f, 0.09f);
    if (!valid) { c.ttf(bold, r.x + 24, r.y + RH - 30 - (int)Canvas::capHeight(bold, 58), "-", 58, DIM); continue; }
    const float VEM = 58;
    int vy = r.y + RH - 30 - (int)Canvas::capHeight(bold, VEM);
    if (i == 0) {
      snprintf(buf, sizeof buf, "%d\xC2\xB0", (int)lroundf(w->feels));
      c.ttf(bold, r.x + 24, vy, buf, VEM, WHITE, 1.f, -0.02f);
    } else if (i == 1) {
      snprintf(buf, sizeof buf, "%d", w->humidity);
      int bw = c.ttf(bold, r.x + 24, vy, buf, VEM, WHITE, 1.f, -0.02f);
      c.ttf(bold, r.x + 24 + bw + 4, vy + (int)(Canvas::capHeight(bold, VEM) - Canvas::capHeight(bold, 28)), "%", 28, HUE[1]);
    } else if (i == 2) {
      snprintf(buf, sizeof buf, "%d", (int)lroundf(w->wind));
      int bw = c.ttf(bold, r.x + 24, vy, buf, VEM, WHITE, 1.f, -0.02f);
      c.ttf(med, r.x + 24 + bw + 8, vy + (int)(Canvas::capHeight(bold, VEM) - Canvas::capHeight(med, 22)), s.imperial ? "mph" : "km/h", 22, HUE[2]);
    } else {
      char t1[8], t2[8];
      fmtMinutes(t1, sizeof t1, w->sunrise);
      fmtMinutes(t2, sizeof t2, w->sunset);
      const float EM2 = 38;
      int y1 = r.y + 70, y2 = r.y + 70 + 52;
      float labH = Canvas::capHeight(med, 16), valH = Canvas::capHeight(bold, EM2);
      c.ttf(bold, r.x + 24, y1 + (int)(valH - labH), "RISE", 16, GREY, 1.f, 0.09f);
      c.ttf(bold, r.x + 92, y1, t1, EM2, WHITE);
      c.ttf(bold, r.x + 24, y2 + (int)(valH - labH), "SET", 16, GREY, 1.f, 0.09f);
      c.ttf(bold, r.x + 92, y2, t2, EM2, WHITE);
    }
  }
}

static float easeOut(float t) { t = t < 0 ? 0 : (t > 1 ? 1 : t); return 1 - (1 - t) * (1 - t) * (1 - t); }

void renderTime(Canvas& c, const RenderState& s) {
  if (!s.hasTime) return;
  Font* bold = fontBold();
  TimeGeom g = timeGeom(c);
  float capH = Canvas::capHeight(bold, g.em);
  const int Y = TILE_TIME.y + 96;
  char t[5] = {char('0' + s.hour / 10), char('0' + s.hour % 10), char('0' + s.min / 10), char('0' + s.min % 10), 0};
  float e = easeOut(s.slide);
  const float TRAVEL = 36;
  for (int i = 0; i < 4; i++) {
    float px = g.x0 + (i < 2 ? i * g.cell : 2 * g.cell + g.colonW + (i - 2) * g.cell);
    auto put = [&](char ch, float dy, float alpha) {
      if (alpha <= 0.01f) return;
      char str[2] = {ch, 0};
      float adv = Canvas::advance(bold, ch, g.em);
      c.ttf(bold, (int)(px + (g.cell - adv) / 2), Y + (int)dy, str, g.em, WHITE, alpha, 0);
    };
    if (s.slide < 1 && s.prevTime[0] && s.prevTime[i] != t[i]) {
      put(s.prevTime[i], -e * TRAVEL, 1 - e);
      put(t[i], (1 - e) * TRAVEL, e);
    } else {
      put(t[i], 0, 1.f);
    }
  }
  uint32_t acc = packf(curAcc);
  float cx = g.x0 + 2 * g.cell + g.colonW / 2, r = g.em * 0.05f;
  float pulse = 0.4f + 0.6f * (0.5f + 0.5f * cosf(s.subsec * 2 * 3.14159265f));
  c.circle(cx, Y + capH * 0.30f, r, acc, pulse);
  c.circle(cx, Y + capH * 0.70f, r, acc, pulse);

  // thin progress bar for the current minute
  float bx0 = TILE_TIME.x + PAD, bx1 = TILE_TIME.x + TILE_TIME.w - PAD, by = TILE_TIME.y + TILE_TIME.h - 38;
  c.capsule(bx0, by, bx1, by, 3, 0x3A3A3A);
  float f = (s.sec + s.subsec) / 60.f;
  if (f > 1) f = 1;
  if (f > 0.004f) c.capsule(bx0, by, bx0 + (bx1 - bx0) * f, by, 3, WHITE);
}

void renderClock(Canvas& c, const RenderState& s) {
  renderBase(c, s);
  renderTime(c, s);
}
