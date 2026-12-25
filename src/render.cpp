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
    case CLEAR:  return day ? 0xFFC83D : 0x9FB4FF;
    case PARTLY: return day ? 0x6FB6FF : 0x8FA0D8;
    case CLOUDY: return day ? 0xA9B7C6 : 0x6F7F94;
    case FOG:    return day ? 0xC5CED6 : 0x7F8A94;
    case RAINY:  return day ? 0x4DA3FF : 0x3A78C4;
    case SNOWY:  return day ? 0xCFE8FF : 0x8FB0D6;
    case STORM:  return day ? 0xFFD23F : 0xD9AE2E;  // yellow, like the lightning bolt
  }
  return 0xFFFFFF;
}
// Colour that tints the page wash and the weather tile. Same as the accent, except storms: dark slate.
static uint32_t washFor(Kind k, bool day) {
  if (k == STORM) return day ? 0x5B6B82 : 0x44526A;
  return accentFor(k, day);
}

// The accent eases towards its target so weather changes fade instead of jumping.
static float curAcc[3], curWash[3];
static bool haveCur = false, settled = true;
bool skySettled() { return settled; }
static void unpack(uint32_t c, float* o) { o[0] = (c >> 16) & 255; o[1] = (c >> 8) & 255; o[2] = c & 255; }
static uint32_t packf(const float* o) { return ((uint32_t)(o[0] + 0.5f) << 16) | ((uint32_t)(o[1] + 0.5f) << 8) | (uint32_t)(o[2] + 0.5f); }

static void easeAccent(uint32_t target, uint32_t washTarget, bool snap) {
  float t[3], u[3];
  unpack(target, t);
  unpack(washTarget, u);
  if (snap || !haveCur) { for (int i = 0; i < 3; i++) { curAcc[i] = t[i]; curWash[i] = u[i]; } haveCur = true; settled = true; return; }
  float maxd = 0;
  for (int i = 0; i < 3; i++) {
    curAcc[i] += (t[i] - curAcc[i]) * 0.3f; curWash[i] += (u[i] - curWash[i]) * 0.3f;
    maxd = fmaxf(maxd, fmaxf(fabsf(t[i] - curAcc[i]), fabsf(u[i] - curWash[i])));
  }
  settled = maxd < 1.5f;
  if (settled) for (int i = 0; i < 3; i++) { curAcc[i] = t[i]; curWash[i] = u[i]; }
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
// Sticker style: every shape gets a soft dark outline, thicker rounder forms.
static const uint32_t OUTLINE = 0x0C1018;
static const float OUT_A = 0.55f;

static void cloud(Canvas& c, float cx, float cy, float s, uint32_t col) {
  float o = 4.5f * s;
  c.capsule(cx - 30 * s, cy + 14 * s, cx + 30 * s, cy + 14 * s, 17 * s + o, OUTLINE, OUT_A);
  c.circle(cx - 14 * s, cy, 20 * s + o, OUTLINE, OUT_A);
  c.circle(cx + 8 * s, cy - 10 * s, 27 * s + o, OUTLINE, OUT_A);
  c.capsule(cx - 30 * s, cy + 14 * s, cx + 30 * s, cy + 14 * s, 17 * s, col);
  c.circle(cx - 14 * s, cy, 20 * s, col);
  c.circle(cx + 8 * s, cy - 10 * s, 27 * s, col);
  // soft shading under the belly and a bright cap on top
  c.capsule(cx - 26 * s, cy + 26 * s, cx + 26 * s, cy + 26 * s, 5 * s, Canvas::mix(col, 0x000000, 0.18f), 0.55f);
  c.circle(cx + 2 * s, cy - 24 * s, 7 * s, 0xFFFFFF, 0.28f);
}

static void sun(Canvas& c, float cx, float cy, float s) {
  c.circle(cx, cy, 36 * s, GOLD, 0.16f);
  for (int i = 0; i < 8; i++) {  // short chunky rays
    float a = i * 3.14159265f / 4;
    c.capsule(cx + cosf(a) * 33 * s, cy + sinf(a) * 33 * s, cx + cosf(a) * 42 * s, cy + sinf(a) * 42 * s, 6.2f * s + 2.f * s, OUTLINE, 0.35f);
    c.capsule(cx + cosf(a) * 33 * s, cy + sinf(a) * 33 * s, cx + cosf(a) * 42 * s, cy + sinf(a) * 42 * s, 5.2f * s, GOLD);
  }
  c.circle(cx, cy, 25 * s, OUTLINE, 0.4f);
  c.circle(cx, cy, 23 * s, GOLD);
  c.circle(cx - 7 * s, cy - 8 * s, 8 * s, 0xFFFFFF, 0.38f);  // glossy highlight
}

static const float PI_F = 3.14159265f;

// Moon with the real phase (0 = new, 0.5 = full): dark outline, limb shading, craters, faint earthshine on the dark side.
static void moon(Canvas& c, float x, float y, float s, float phase) {
  const float R = 30 * s;
  float ct = cosf(2 * PI_F * phase);
  bool waxing = phase < 0.5f;
  // how much of the moon is lit at an offset from its centre (disc edge x phase terminator), 0..1
  auto litCov = [&](float dx, float dy) {
    float disc = fminf(fmaxf(R - sqrtf(dx * dx + dy * dy) + 0.5f, 0.f), 1.f);
    if (disc <= 0) return 0.f;
    float ny = dy / R, nx = dx / R;
    float xt = ct * sqrtf(fmaxf(1 - ny * ny, 0.f));
    float edge = waxing ? (nx - xt) : (-nx - xt);
    return disc * fminf(fmaxf(edge * R * 0.5f + 0.5f, 0.f), 1.f);
  };
  {  // sticker outline that hugs only the lit part: the lit shape grown by ~3 px
    const float G = 3.2f * s;
    for (int py = (int)(y - R - 6); py <= (int)(y + R + 6); py++)
      for (int px = (int)(x - R - 6); px <= (int)(x + R + 6); px++) {
        float dx = px + 0.5f - x, dy = py + 0.5f - y, m = litCov(dx, dy);
        for (int k = 0; k < 12 && m < 1.f; k++) {
          float an = k * PI_F / 6.f;
          m = fmaxf(m, litCov(dx + cosf(an) * G, dy + sinf(an) * G));
        }
        if (m > 0) c.blend(px, py, OUTLINE, 0.6f * m);
      }
  }
  static const float CR[6][3] = {{-0.30f, -0.28f, 0.20f}, {0.30f, 0.06f, 0.27f}, {-0.14f, 0.42f, 0.15f}, {0.44f, -0.42f, 0.11f}, {-0.52f, 0.12f, 0.10f}, {0.08f, -0.55f, 0.09f}};
  for (int py = (int)(y - R - 2); py <= (int)(y + R + 2); py++)
    for (int px = (int)(x - R - 2); px <= (int)(x + R + 2); px++) {
      float dx = px + 0.5f - x, dy = py + 0.5f - y;
      float disc = fminf(fmaxf(R - sqrtf(dx * dx + dy * dy) + 0.5f, 0.f), 1.f);
      if (disc <= 0) continue;
      float ny = dy / R, nx = dx / R;
      float xt = ct * sqrtf(fmaxf(1 - ny * ny, 0.f));
      float edge = waxing ? (nx - xt) : (-nx - xt);
      float lit = fminf(fmaxf(edge * R * 0.5f + 0.5f, 0.f), 1.f);
      uint32_t col = Canvas::mix(0x6F7FA8, 0xFFF3C4, lit);
      float rr = nx * nx + ny * ny;
      col = Canvas::mix(col, 0x8A7F5C, 0.30f * rr * lit);   // limb darkening
      col = Canvas::mix(col, 0x5A6A90, 0.18f * (1.f - lit) * (1.f - rr));  // faint rounded shading on the dark side
      col = Canvas::mix(col, 0xFFFFFF, 0.16f * lit * fmaxf(0.f, -nx * 0.6f - ny * 0.8f));  // soft sheen, upper left
      for (int k = 0; k < 6; k++) {  // craters
        float cdx = nx - CR[k][0], cdy = ny - CR[k][1], d = sqrtf(cdx * cdx + cdy * cdy) / CR[k][2];
        if (d < 1.f) {
          col = Canvas::mix(col, 0xA89A66, 0.55f * lit * (1.f - d * d));
          col = Canvas::mix(col, 0x3E4A66, 0.55f * (1.f - lit) * (1.f - d * d));  // craters stay faintly visible on the dark side
          if (d > 0.7f && cdx + cdy > 0) col = Canvas::mix(col, 0xFFFFFF, 0.25f * lit);  // lit rim, lower right
        }
      }
      c.blend(px, py, col, disc * (0.34f + 0.66f * lit));  // dark side stays faintly visible (earthshine)
      float rim = fmaxf(0.f, 1.f - fabsf(sqrtf(dx * dx + dy * dy) - R + 1.0f) / 1.3f);  // thin ring marks the unlit edge
      if (rim > 0) c.blend(px, py, 0x8FA0C8, 0.35f * rim * (1.f - lit));
    }
}

static void drops(Canvas& c, float cx, float cy, float s, bool heavy) {
  int n = heavy ? 4 : 3;
  for (int i = 0; i < n; i++) {
    float x = cx + (i - (n - 1) / 2.f) * 19 * s, y = cy + 38 * s + (i % 2) * 6 * s;
    c.capsule(x, y, x - 6 * s, y + 15 * s, 5.4f * s, OUTLINE, 0.45f);
    c.capsule(x, y, x - 6 * s, y + 15 * s, 4.4f * s, RAIN);
  }
}

static void flakes(Canvas& c, float cx, float cy, float s) {
  for (int i = 0; i < 3; i++) {
    float x = cx + (i - 1) * 21 * s, y = cy + 40 * s + (i % 2) * 8 * s;
    c.circle(x, y, 6.6f * s, OUTLINE, 0.45f);
    c.circle(x, y, 5.4f * s, SNOW);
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
static const char* DAYS3_SV[] = {"S\xC3\xB6n", "M\xC3\xA5n", "Tis", "Ons", "Tors", "Fre", "L\xC3\xB6r"};
static const char* MONTHS[] = {"January", "February", "March", "April", "May", "June", "July", "August",
                               "September", "October", "November", "December"};
static const char* MONTHS3[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
static const char* MONTHS3_SV[] = {"jan", "feb", "mar", "apr", "maj", "jun", "jul", "aug", "sep", "okt", "nov", "dec"};

static const float GEM = 60;  // greeting script size
static const int TILE_R = 28;
static const int PAD = 32;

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

// Time geometry shared by the base and time layers. In screensaver mode the clock fills the screen.
// Digits are placed by their visible ink so the gap inside the hour pair equals the gap inside the minute
// pair, with the colon exactly between the two pairs; the whole clock is centred in its area.
struct TimeGeom { float em, emFull; int Y; float cx; };
static const float CLOCK_SCALE = 0.95f;  // digits are 5 % smaller than the size that fills the area; the colon keeps its place
static const float GAP_D = 0.09f, GAP_C = 0.10f, DOT_D = 0.10f;  // digit gap, digit-to-colon gap, colon dot size (x em)
static TimeGeom timeGeom(Canvas& c, bool saver) {
  Font* bold = fontHeavy();
  float maxIw = 0;
  for (char d = '0'; d <= '9'; d++) { float l, r; Canvas::inkBounds(bold, d, 100, &l, &r); if (r - l > maxIw) maxIw = r - l; }
  float total100 = 4 * maxIw + 2 * GAP_D * 100 + 2 * GAP_C * 100 + DOT_D * 100;  // worst case (all widest digits)
  float availW = saver ? (float)(c.w - 2 * 90) : (float)(TILE_TIME.w - 4);
  float em = 100 * availW / total100;
  if (em > (saver ? 420.f : 300.f)) em = saver ? 420.f : 300.f;
  TimeGeom g;
  g.emFull = em;
  g.em = saver ? em : em * CLOCK_SCALE;
  if (saver) {
    g.cx = c.w / 2.f;
    g.Y = (int)((c.h - Canvas::capHeight(bold, em)) / 2.f);
  } else {
    g.cx = TILE_TIME.x + TILE_TIME.w / 2.f;  // centred on the page next to the weather box
    g.Y = TILE_TIME.y + 128;
  }
  return g;
}

struct TimeLayout { float pen[4]; float colonCx; };
static void timeLayout(const TimeGeom& g, const char* t, TimeLayout& L) {
  // The colon never moves: the hour pair ends a fixed distance left of it and the minute pair starts the same
  // distance right of it, so only the outer digits shift (smoothly) when the numbers change.
  Font* bold = fontHeavy();
  float l[4], r[4], iw[4];
  for (int i = 0; i < 4; i++) { Canvas::inkBounds(bold, t[i], g.em, &l[i], &r[i]); iw[i] = r[i] - l[i]; }
  float gd = g.em * GAP_D, gc = g.em * GAP_C, dd = g.em * DOT_D;
  L.colonCx = g.cx;
  float hEnd = g.cx - dd / 2.f - gc;       // ink right edge of the second hour digit
  float mStart = g.cx + dd / 2.f + gc;     // ink left edge of the first minute digit
  L.pen[1] = hEnd - iw[1] - l[1];
  L.pen[0] = hEnd - iw[1] - gd - iw[0] - l[0];
  L.pen[2] = mStart - l[2];
  L.pen[3] = mStart + iw[2] + gd - l[3];
}


// Minutes since local midnight for the clock, or -1.
static int nowMin(const RenderState& s) { return s.hasTime ? s.hour * 60 + s.min : -1; }

// 0..1: how close we are to sunrise/sunset (peaks at the moment itself, fades over 75 minutes).
static float goldenHour(const RenderState& s) {
  const Weather* w = s.weather;
  int n = nowMin(s);
  if (!w || !w->valid || n < 0 || w->sunrise < 0 || w->sunset < 0) return 0;
  float d = fminf((float)abs(n - w->sunrise), (float)abs(n - w->sunset));
  return d >= 75 ? 0.f : 1.f - d / 75.f;
}

// ======================= BRIGHTNESS LEVELS: change times and strengths here =======================
//   DAY     sunrise .. sunset                       as bright as it gets
//   EVENING sunset .. 22:00, and 06:30 .. sunrise   night colours, but bright and easy to read
//   NIGHT   22:00 .. 06:30                          dark, with slightly brighter small text
// If it is already past 22:00 at sunset the screen goes straight to NIGHT; if the sun is up before 06:30 it is DAY from sunrise.
static const int EVENING_UNTIL_MIN = 22 * 60;       // evening -> night
static const int MORNING_FROM_MIN = 6 * 60 + 30;    // night -> evening (when the sun is not up yet)
static const int SUNSET_MOMENT_MIN = 2;             // the orange sunset/sunrise screen lasts this many minutes
static const int FADE_MINUTES = 6;                  // a change of level fades in this many one-minute steps
struct BrightLevel {
  int dimQ;        // overall brightness, 256 = full
  int textDimQ;    // brightness of small text (0 = same as overall)
  float textLift;  // small grey text is pushed this far towards white (0..1)
  float tileLift;  // boxes are made this much lighter (0..1)
};
static const BrightLevel LEVELS[3] = {
  {256, 0, 0.00f, 0.00f},    // DAY
  {240, 256, 0.30f, 0.035f}, // EVENING
  {128, 160, 0.80f, 0.00f},  // NIGHT
};
// ====================================================================================================

static float gLift = 0, gTileLift = 0;

static int levelAt(int n, const Weather* w) {  // 0 = day, 1 = evening, 2 = night
  int sr = w->sunrise, ss = w->sunset + SUNSET_MOMENT_MIN;
  if (n >= sr && n < ss) return 0;
  if (n >= ss) return n >= EVENING_UNTIL_MIN ? 2 : 1;
  return n >= MORNING_FROM_MIN ? 1 : 2;  // before sunrise
}

// Level parameters for now, fading between levels: the mean of the last FADE_MINUTES minutes' levels.
static BrightLevel brightFor(const RenderState& s) {
  const Weather* w = s.weather;
  int n = s.hasTime ? s.hour * 60 + s.min : -1;
  if (!w || !w->valid || n < 0 || w->sunrise < 0 || w->sunset <= w->sunrise) return LEVELS[0];
  float v = 0;
  for (int k = 0; k < FADE_MINUTES; k++) v += levelAt((n - k + 1440) % 1440, w);
  v /= FADE_MINUTES;
  int i = (int)v;
  if (i > 1) i = 1;
  float f = v - i;
  const BrightLevel &a = LEVELS[i], &b = LEVELS[i + 1];
  BrightLevel o;
  o.dimQ = (int)(a.dimQ + (b.dimQ - a.dimQ) * f + 0.5f);
  int ta = a.textDimQ ? a.textDimQ : a.dimQ, tb = b.textDimQ ? b.textDimQ : b.dimQ;
  o.textDimQ = (int)(ta + (tb - ta) * f + 0.5f);
  o.textLift = a.textLift + (b.textLift - a.textLift) * f;
  o.tileLift = a.tileLift + (b.tileLift - a.tileLift) * f;
  return o;
}

bool renderIsDay(const RenderState& s) {
  const Weather* w = s.weather;
  if (!w || !w->valid) return true;
  int n = s.hasTime ? s.hour * 60 + s.min : -1;
  if (n < 0 || w->sunrise < 0 || w->sunset <= w->sunrise) return w->isDay;
  return n >= w->sunrise && n < w->sunset + SUNSET_MOMENT_MIN;
}

// Small grey text must stay readable in the evening and at night: lean it towards white first.
static uint32_t lift(uint32_t col) { return gLift <= 0.f ? col : Canvas::mix(col, 0xFFFFFF, gLift); }

// 1 = sunrise, 2 = sunset during the two minutes it happens (a little golden-hour moment), else 0.
static int sunMoment(const RenderState& s) {
  const Weather* w = s.weather;
  int n = nowMin(s);
  if (!w || !w->valid || n < 0 || s.saver) return 0;
  if (w->sunrise >= 0 && n >= w->sunrise && n <= w->sunrise + 1) return 1;
  if (w->sunset >= 0 && n >= w->sunset && n <= w->sunset + 1) return 2;
  return 0;
}

// The location service gives English city names; show the usual Swedish name where there is one.
static const char* swedishCity(const char* en) {
  static const char* T[][2] = {{"Rome", "Rom"}, {"Gothenburg", "G\xC3\xB6teborg"}, {"Copenhagen", "K\xC3\xB6penhamn"}, {"Moscow", "Moskva"},
                               {"Prague", "Prag"}, {"Vienna", "Wien"}, {"Athens", "Aten"}, {"Lisbon", "Lissabon"}, {"Brussels", "Bryssel"},
                               {"Venice", "Venedig"}, {"Warsaw", "Warszawa"}, {"Helsingborg", "Helsingborg"}};
  for (auto& t : T) if (strcmp(en, t[0]) == 0) return t[1];
  return en;
}

void renderBase(Canvas& c, const RenderState& s) {
  const Weather* w = s.weather;
  Font* bold = fontBold();
  Font* med = fontMedium();
  Font* hand = fontHand();
  Font* heavy = fontHeavy();
  bool valid = w && w->valid;
  bool day = renderIsDay(s);
  Kind k = valid ? kindOf(w->code) : CLEAR;
  float gold = goldenHour(s);
  if (!day && valid && s.hasTime && s.hour * 60 + s.min >= w->sunset) gold = 0;  // once the sun has set: night colours, no golden glow
  BrightLevel lv = brightFor(s);
  Canvas::dimQ = lv.dimQ;
  Canvas::textDimQ = lv.textDimQ;
  gLift = lv.textLift;
  gTileLift = lv.tileLift;
  if (s.saver) { if (Canvas::dimQ > 70) Canvas::dimQ = 70; Canvas::textDimQ = 0; gLift = 0; gTileLift = 0; }  // screensaver: dim, never bright
  int moment = sunMoment(s);
  const bool sv = s.sv;
  auto day3 = [&](int i) { return sv ? DAYS3_SV[i % 7] : DAYS3[i % 7]; };
  const uint32_t GREY = lift(::GREY), DIM = lift(::DIM);
  float warm = 0.5f * gold + (moment ? 0.35f : 0.f);
  easeAccent(Canvas::mix(accentFor(k, day), 0xFF7A33, warm), Canvas::mix(washFor(k, day), 0xFF7A33, warm), s.snapSky);
  uint32_t acc = packf(curAcc), wash = packf(curWash);
  char buf[96];

  if (s.saver) {  // screensaver: pure black page, the time layer draws the big clock
    c.rect(0, 0, c.w, c.h, 0x000000);
    return;
  }

  // page: near-black, with a faint wash of the accent colour at the top (much warmer at sunrise/sunset)
  uint32_t cols[3] = {Canvas::mix(0x0A0A0A, moment ? 0xFF7A33 : wash, moment ? 0.45f : 0.14f + 0.12f * gold), 0x0A0A0A, 0x060606};
  float pos[3] = {0.f, 0.55f, 1.f};
  c.gradientStops(cols, pos, 3);

  // ---- raised tiles: glows first (so they sit behind everything), then the tile bodies
  const int RY = 384, RH = 184;
  // bottom row: forecast | humidity + wind share one box | sun (wide, big arc)
  const Rect FC{32, RY, 384, RH}, HW{432, RY, 190, RH}, SUN{638, RY, 354, RH};
  Rect all[4] = {TILE_WEATHER, FC, HW, SUN};  // the clock has no box: it sits straight on the page
  uint32_t wbase = Canvas::mix(TILE, wash, 0.30f);
  Canvas::grain = 1.1f;  // fine film grain on the tile surfaces
  for (int i = 0; i < 4; i++) {
    const Rect& r = all[i];
    uint32_t base = i == 0 ? wbase : Canvas::mix(0x242424, wash, 0.025f);
    if (moment) base = Canvas::mix(base, 0xFF7A33, 0.10f);
    if (gTileLift > 0.f) base = Canvas::mix(base, 0xFFFFFF, gTileLift);
    c.roundRectV((float)r.x, (float)r.y, (float)r.w, (float)r.h, TILE_R, Canvas::mix(base, 0xFFFFFF, 0.05f), Canvas::mix(base, 0x000000, 0.12f));
  }
  Canvas::grain = 0;

  // ---- time tile: city + date on top, big time, progress bar (drawn by renderTime)
  int tx = TILE_TIME.x + 8, ty = TILE_TIME.y;
  const int rightX = TILE_TIME.x + TILE_TIME.w - 8;
  if (s.hasTime) {
    const char* greet = sv ? (s.hour < 5 ? "God natt" : (s.hour < 10 ? "God morgon" : (s.hour < 12 ? "God f\xC3\xB6rmiddag" : (s.hour < 18 ? "God eftermiddag" : (s.hour < 22 ? "God kv\xC3\xA4ll" : "God natt")))))
                           : (s.hour < 5 ? "Good night" : (s.hour < 12 ? "Good morning" : (s.hour < 18 ? "Good afternoon" : (s.hour < 22 ? "Good evening" : "Good night"))));
    // big flowing script greeting on the left (white)
    if (moment) { greet = sv ? (moment == 1 ? "Soluppg\xC3\xA5ng" : "Solnedg\xC3\xA5ng") : (moment == 1 ? "Sunrise" : "Sunset"); }
    c.ttf(hand, tx - 3, ty + 14, greet, GEM, moment ? 0xFFC58A : WHITE);
    // city (with accent dot) and short date, right-aligned in two lines
    snprintf(buf, sizeof buf, "%s %d %s", day3(s.wday), s.mday, sv ? MONTHS3_SV[s.mon % 12] : MONTHS3[s.mon % 12]);
    c.ttf(med, rightX - Canvas::ttfWidth(med, buf, 22), ty + 46, buf, 22, GREY);
    if (valid && w->hasLocation && w->city[0]) {
      const char* city = sv ? swedishCity(w->city) : w->city;
      int cw = Canvas::ttfWidth(bold, city, 24);
      c.ttf(bold, rightX - cw, ty + 14, city, 24, WHITE);
      c.circle(rightX - cw - 16, ty + 24, 5.5f, acc);
    }
  } else {
    c.ttf(bold, tx, TILE_TIME.y + 130, sv ? "H\xC3\xA4mtar tiden..." : "Syncing time...", 54, GREY);
  }

  // ---- weather tile content
  const int wx = TILE_WEATHER.x + 28, wy = TILE_WEATHER.y + 28, ww = TILE_WEATHER.w - 56;
  if (s.status) {
    c.ttf(bold, wx, wy, "Offline", 30, WHITE);
    wrapped(c, med, wx, wy + 56, ww, s.status, 26, GREY, 38);
  } else if (!valid) {
    c.ttf(bold, wx, wy, "Weather", 30, WHITE);
    wrapped(c, med, wx, wy + 56, ww, sv ? "Laddar..." : "Loading...", 26, GREY, 38);
  } else {
    c.ttf(bold, wx, wy, sv ? weatherLabelSv(w->code) : weatherLabel(w->code), 30, WHITE);
    snprintf(buf, sizeof buf, sv ? "K\xC3\xA4nns som %d\xC2\xB0" : "Feels like %d\xC2\xB0", (int)lroundf(w->feels));
    c.ttf(med, wx, wy + 48, buf, sv ? 20 : 22, GREY);
    icon(c, TILE_WEATHER.x + TILE_WEATHER.w - 88, TILE_WEATHER.y + 132, 104, w->code, day, moonPhase(s));
    if (w->rainState) {
      int el = s.hasTime ? (s.hour * 60 + s.min - w->rainFetchMin + 1440) % 1440 : 0;
      if (el > 120) el = 0;
      int in = w->rainIn >= 0 ? w->rainIn - el : -1;
      // name what is falling consistently with the title: while it is falling now, go by the weather code
      int wc = w->code;
      bool snowCode = (wc >= 71 && wc <= 77) || wc == 85 || wc == 86;
      const char* what = w->rainState == 3 ? (snowCode ? "Snow" : (wc >= 95 ? "Storm" : "Rain")) : (w->rainIsSnow ? "Snow" : "Rain");
      bool flake = what[0] == 'S' && what[1] == 'n' && w->rainState != 1;
      char tm[16];
      auto fmtIn = [&](int m) { if (m < 60) snprintf(tm, sizeof tm, "%d min", m < 1 ? 1 : m); else snprintf(tm, sizeof tm, "%d h", (m + 30) / 60); };
      bool wet = w->rainState != 1;
      bool isSnowW = what[1] == 'n', isStormW = what[0] == 'S' && what[1] == 't';
      const char* noun = sv ? (isSnowW ? "Sn\xC3\xB6" : (isStormW ? "\xC3\x85ska" : "Regn")) : what;
      if (w->rainState == 1) snprintf(buf, sizeof buf, sv ? "Torrt i 12 h" : "Dry for 12 h");
      else if (w->rainState == 2) { fmtIn(in); snprintf(buf, sizeof buf, sv ? "%s om %s" : "%s in %s", noun, tm); if (in < 1) snprintf(buf, sizeof buf, sv ? "%s b\xC3\xB6rjar" : "%s starting", noun); }
      else if (in < 0) snprintf(buf, sizeof buf, sv ? "%s hela dagen" : "%s all day", noun);
      else { fmtIn(in); if (sv) snprintf(buf, sizeof buf, "Slutar om %s", tm); else snprintf(buf, sizeof buf, "%s stops in %s", what, tm); }
      uint32_t dc = !wet ? DIM : Canvas::mix(acc, 0xFFFFFF, 0.3f);
      // own pill at the bottom of the tile, clearly separated from the temperature above it
      const float pem = 22;  // one text size for every message
      const float SPACE_EXTRA = 0.07f;  // words get a normal gap (the font's own space is a little tight at this size)
      auto spacedWidth = [&](const char* t) {
        int tw0 = 0; const char* p = t;
        while (*p) { const char* q = strchr(p, ' '); int len = q ? (int)(q - p) : (int)strlen(p); char word[64]; snprintf(word, sizeof word, "%.*s", len, p);
          tw0 += Canvas::ttfWidth(bold, word, pem); if (!q) break; tw0 += (int)(Canvas::advance(bold, ' ', pem) + SPACE_EXTRA * pem); p = q + 1; }
        return tw0;
      };
      int ph = 42, tw = spacedWidth(buf), pw = tw + 58;
      int px0 = wx - 4, py0 = TILE_WEATHER.y + TILE_WEATHER.h - 24 - ph;
      c.roundRect((float)px0, (float)py0, (float)pw, (float)ph, ph / 2.f, 0x000000, 0.28f);
      float dx = px0 + 22, dy = py0 + ph / 2.f;
      if (isStormW && wet) {  // small lightning bolt
        bolt(c, dx - 0.9f, dy - 19.8f, 0.45f);
      } else if (flake) {  // snowflake: three crossing strokes
        for (int a2 = 0; a2 < 3; a2++) {
          float an = a2 * 3.14159265f / 3.f, ax = cosf(an) * 8.5f, ay = sinf(an) * 8.5f;
          c.capsule(dx - ax, dy - ay, dx + ax, dy + ay, 1.5f, dc);
        }
      } else {  // water drop
        c.circle(dx, dy + 3 - 2, 6.2f, dc);
        c.triangle(dx, dy - 12, dx - 5.6f, dy - 1.5f, dx + 5.6f, dy - 1.5f, dc);
      }
      {  // draw word by word with the normal gap
        int tx2 = px0 + 40, ty3 = py0 + (int)((ph - Canvas::capHeight(bold, pem)) / 2);
        const char* p = buf;
        while (*p) {
          const char* q = strchr(p, ' '); int len = q ? (int)(q - p) : (int)strlen(p); char word[64]; snprintf(word, sizeof word, "%.*s", len, p);
          tx2 += c.ttf(bold, tx2, ty3, word, pem, wet ? WHITE : GREY);
          if (!q) break;
          tx2 += (int)(Canvas::advance(bold, ' ', pem) + SPACE_EXTRA * pem); p = q + 1;
        }
      }
    }
    snprintf(buf, sizeof buf, "%d\xC2\xB0", (int)lroundf(w->temp));
    float em = 96;
    c.ttf(heavy, wx - 4, TILE_WEATHER.y + TILE_WEATHER.h - 100 - (int)Canvas::capHeight(bold, em), buf, em, WHITE, 1.f, -0.03f);
  }

  // ---- bottom row
  const uint32_t HUMC = Canvas::mix(acc, 0xFFFFFF, 0.25f), SUNC = HUMC;
  const uint32_t LAB = lift(0x8E8E8E);
  // forecast: five columns (weekday, icon, high, low); today gets a soft pill
  if (valid) {
    const Rect& r = FC;
    int n = w->fcount < 5 ? w->fcount : 5;
    float colW = (r.w - 24) / 5.f;
    for (int d = 0; d < n; d++) {
      float cx = r.x + 12 + colW * (d + 0.5f);
      if (d == 0) c.roundRect(cx - colW / 2 + 3, r.y + 14, colW - 6, r.h - 28, 18, 0xFFFFFF, 0.07f);
      c.ttf(med, (int)(cx - Canvas::ttfWidth(med, d == 0 ? (sv ? "Idag" : "Today") : day3(s.wday + d), 17) / 2.f), r.y + 28,
            d == 0 ? (sv ? "Idag" : "Today") : day3(s.wday + d), 17, d == 0 ? WHITE : GREY);
      static uint16_t before[60 * 60];
      c.snapshot((int)cx - 30, r.y + 52, 60, 60, before);
      icon(c, cx, r.y + 84, 52, w->fday[d].code, true, 0.5f);
      c.desaturateDiff((int)cx - 30, r.y + 52, 60, 60, 0.78f, Canvas::mix(acc, 0xFFFFFF, 0.55f), 0.6f, before);  // only the icon, not the box behind it
      snprintf(buf, sizeof buf, "%d\xC2\xB0", (int)lroundf(w->fday[d].hi));
      c.ttf(heavy, (int)(cx - Canvas::ttfWidth(heavy, buf, 24) / 2.f), r.y + 118, buf, 24, WHITE);
      snprintf(buf, sizeof buf, "%d\xC2\xB0", (int)lroundf(w->fday[d].lo));
      c.ttf(med, (int)(cx - Canvas::ttfWidth(med, buf, 20) / 2.f), r.y + 150, buf, 20, GREY);
    }
  }

  // humidity (top half) and wind (bottom half) share one box
  {
    const Rect& r = HW;
    c.ttf(med, r.x + 22, r.y + 20, sv ? "FUKTIGHET" : "HUMIDITY", 17, LAB, 1.f, 0.08f);
    c.ttf(med, r.x + 22, r.y + r.h / 2 + 18, sv ? "VIND" : "WIND", 17, LAB, 1.f, 0.08f);
    if (valid) {
      const float VE = 40;
      int capV = (int)Canvas::capHeight(heavy, VE);
      snprintf(buf, sizeof buf, "%d", w->humidity);
      int vy = r.y + 44;
      int bw = c.ttf(heavy, r.x + 22, vy, buf, VE, WHITE, 1.f, -0.02f);
      c.ttf(bold, r.x + 22 + bw + 3, vy + capV - (int)Canvas::capHeight(bold, 20), "%", 20, HUMC);
      float bx0 = r.x + 22, bx1 = r.x + r.w - 22, by = r.y + r.h / 2 - 9;
      c.capsule(bx0, by, bx1, by, 2.5f, 0x3A3A3A);
      float f = fminf(fmaxf(w->humidity / 100.f, 0.f), 1.f);
      if (f > 0.02f) c.capsule(bx0, by, bx0 + (bx1 - bx0) * f, by, 2.5f, HUMC);
      c.ttf(med, r.x + 22 + Canvas::ttfWidth(med, sv ? "VIND" : "WIND", 17, 0.08f) + 8, r.y + r.h / 2 + 18, s.imperial ? "mph" : "km/h", 17, LAB);
      snprintf(buf, sizeof buf, "%d", (int)lroundf(w->wind));
      int wy2 = r.y + r.h / 2 + 46;
      c.ttf(heavy, r.x + 22, wy2, buf, VE, WHITE, 1.f, -0.02f);
      // compass: arrow points the way the wind is blowing (it is reported as the direction it comes FROM)
      float cx = r.x + r.w - 44, cy = wy2 + capV / 2.f, R = 21;
      c.ring(cx, cy, R, 2.f, 0x4A4A4A);
      float a = (w->windDir + 180) * 3.14159265f / 180.f, dx = sinf(a), dy = -cosf(a);
      float tipx = cx + dx * (R - 3), tipy = cy + dy * (R - 3), tailx = cx - dx * (R - 7), taily = cy - dy * (R - 7);
      c.capsule(tailx, taily, cx + dx * 3, cy + dy * 3, 2.0f, 0xFFFFFF);
      c.triangle(tipx, tipy, cx + dx * 3 - dy * 7, cy + dy * 3 + dx * 7, cx + dx * 3 + dy * 7, cy + dy * 3 - dx * 7, 0xFFFFFF);
    } else {
      c.ttf(bold, r.x + 22, r.y + 46, "-", 40, DIM);
      c.ttf(bold, r.x + 22, r.y + r.h / 2 + 46, "-", 40, DIM);
    }
  }

  // sun: wide box with a big arc from sunrise to sunset
  {
    const Rect& r = SUN;
    c.ttf(med, r.x + 24, r.y + 22, sv ? "SOL" : "SUN", 17, LAB, 1.f, 0.08f);
    if (valid) {
      char t1[8], t2[8];
      fmtMinutes(t1, sizeof t1, w->sunrise);
      fmtMinutes(t2, sizeof t2, w->sunset);
      float cx = r.x + r.w / 2.f, base = r.y + 130, R = 128, SY = 0.80f;  // arc sits a little higher so the sun dot clears the times
      float f = -1;
      int n = nowMin(s);
      if (n >= 0 && w->sunrise >= 0 && w->sunset > w->sunrise && n >= w->sunrise && n <= w->sunset) f = (float)(n - w->sunrise) / (w->sunset - w->sunrise);  // only by day: at night the arc stays faint
      const int SEG = 84;
      for (int k = 0; k <= SEG; k++) {
        float t = (float)k / SEG, ang = 3.14159265f * (1 - t);
        bool past = f >= 0 && t <= f;
        c.circle(cx + cosf(ang) * R, base - sinf(ang) * R * SY, past ? 3.4f : 2.4f, past ? SUNC : 0x4A4A4A);
      }
      c.capsule(cx - R - 14, base, cx + R + 14, base, 1.3f, 0x3A3A3A);
      if (f >= 0 && f <= 1) {
        float ang = 3.14159265f * (1 - f), sx = cx + cosf(ang) * R, sy = base - sinf(ang) * R * SY;
        c.circle(sx, sy, 17, SUNC, 0.22f);
        c.circle(sx, sy, 10, SUNC);
        c.circle(sx - 3, sy - 3, 3.5f, 0xFFFFFF, 0.5f);
      }
      // countdown in the empty space under the arc
      if (n >= 0 && w->sunrise >= 0 && w->sunset > w->sunrise) {
        int mins; const char* cap;
        if (n >= w->sunrise && n < w->sunset) { mins = w->sunset - n; cap = sv ? "dagsljus kvar" : "of daylight left"; }
        else { mins = n < w->sunrise ? w->sunrise - n : w->sunrise + 1440 - n; cap = sv ? "till soluppg\xC3\xA5ng" : "until sunrise"; }
        if (mins < 60) snprintf(buf, sizeof buf, "%d min", mins < 1 ? 1 : mins);
        else if (mins % 60 == 0) snprintf(buf, sizeof buf, "%d h", mins / 60);
        else snprintf(buf, sizeof buf, "%d h %d min", mins / 60, mins % 60);
        int capH2 = (int)Canvas::capHeight(bold, 32);
        int vy2 = (int)base - 70 + 6;
        c.ttf(bold, (int)(cx - Canvas::ttfWidth(bold, buf, 32) / 2.f), vy2, buf, 32, WHITE);
        c.ttf(med, (int)(cx - Canvas::ttfWidth(med, cap, 18) / 2.f), vy2 + capH2 + 12, cap, 18, GREY);
      }
      int ty2 = r.y + r.h - 20 - (int)Canvas::capHeight(bold, 22);
      c.ttf(bold, (int)(cx - R - Canvas::ttfWidth(bold, t1, 22) / 2.f), ty2, t1, 22, WHITE);
      c.ttf(bold, (int)(cx + R - Canvas::ttfWidth(bold, t2, 22) / 2.f), ty2, t2, 22, WHITE);
    }
  }
}

static float easeOut(float t) { t = t < 0 ? 0 : (t > 1 ? 1 : t); return 1 - (1 - t) * (1 - t) * (1 - t); }

void renderTime(Canvas& c, const RenderState& s) {
  if (!s.hasTime) return;
  Font* bold = fontHeavy();
  TimeGeom g = timeGeom(c, s.saver);
  float capH = Canvas::capHeight(bold, g.em);
  float capFull = Canvas::capHeight(bold, g.emFull);
  const int Y = g.Y + (int)((capFull - capH) / 2.f + 0.5f);  // digits stay vertically centred where they were
  const float Yc = (float)g.Y;                               // colon dots keep their exact place and size
  char t[5] = {char('0' + s.hour / 10), char('0' + s.hour % 10), char('0' + s.min / 10), char('0' + s.min % 10), 0};
  float e = easeOut(s.slide);
  const float TRAVEL = 36;
  TimeLayout Ln;
  timeLayout(g, t, Ln);
  TimeLayout Lp = Ln;
  bool sliding = s.slide < 1 && s.prevTime[0];
  if (sliding) timeLayout(g, s.prevTime, Lp);  // positions glide from the old layout to the new one
  for (int i = 0; i < 4; i++) {
    float penN = sliding ? Lp.pen[i] + (Ln.pen[i] - Lp.pen[i]) * e : Ln.pen[i];
    auto put = [&](char ch, float dy, float alpha, float pen) {
      if (alpha <= 0.01f) return;
      char str[2] = {ch, 0};
      c.ttf(bold, (int)(pen + 0.5f), Y + (int)dy, str, g.em, WHITE, alpha, 0);
    };
    if (sliding && s.prevTime[i] != t[i]) {
      put(s.prevTime[i], -e * TRAVEL, 1 - e, Lp.pen[i] + (Ln.pen[i] - Lp.pen[i]) * e);
      put(t[i], (1 - e) * TRAVEL, e, penN);
    } else {
      put(t[i], 0, 1.f, penN);
    }
  }
  uint32_t acc = packf(curAcc);
  float cx = sliding ? Lp.colonCx + (Ln.colonCx - Lp.colonCx) * e : Ln.colonCx, r = g.emFull * DOT_D / 2.f;
  float pulse = 0.4f + 0.6f * (0.5f + 0.5f * cosf(s.subsec * 2 * 3.14159265f));
  c.circle(cx, Yc + capFull * 0.30f, r, acc, pulse);
  c.circle(cx, Yc + capFull * 0.70f, r, acc, pulse);
  if (s.slide < 1) {  // colon pops once when the minute changes: an expanding ring around each dot
    float ee = easeOut(s.slide);
    c.ring(cx, Yc + capFull * 0.30f, r + 4 + ee * g.emFull * 0.13f, 2.2f, acc, (1 - ee) * 0.7f);
    c.ring(cx, Yc + capFull * 0.70f, r + 4 + ee * g.emFull * 0.13f, 2.2f, acc, (1 - ee) * 0.7f);
  }
  if (s.hourFx < 1 && !s.saver) {  // on the hour: a soft shine sweeps across the digits
    float p = easeOut(s.hourFx);
    float x0 = TILE_TIME.x - 140 + p * (TILE_TIME.w + 280);
    for (int y = (int)Y - 6; y < (int)(Y + capH + 6); y++) {
      float skew = (y - Y) * 0.45f;
      for (int x = (int)(x0 + skew); x < (int)(x0 + skew + 130); x++) {
        float t = (x - (x0 + skew)) / 130.f, a = (t < 0.5f ? t : 1 - t) * 2 * 0.30f * (1 - s.hourFx * 0.4f);
        if (x >= TILE_TIME.x + 8 && x < TILE_TIME.x + TILE_TIME.w - 8) c.blend(x, y, 0xFFFFFF, a);
      }
    }
  }

}

void renderClock(Canvas& c, const RenderState& s) {
  renderBase(c, s);
  renderTime(c, s);
}
