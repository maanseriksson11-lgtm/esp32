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

struct Sky { uint32_t top, bot; };

// Zenith/horizon colours per weather type, for full day and full night.
static void palette(Kind k, Sky& day, Sky& night) {
  switch (k) {
    case CLEAR:  day = {0x1766D1, 0x56A6E8}; night = {0x050A24, 0x142450}; break;
    case PARTLY: day = {0x2B72C4, 0x6FA3D2}; night = {0x0A1230, 0x1A2646}; break;
    case CLOUDY: day = {0x56647A, 0x8795A8}; night = {0x151A26, 0x2A3140}; break;
    case FOG:    day = {0x7C8794, 0xAEB7C1}; night = {0x232A33, 0x3C444F}; break;
    case RAINY:  day = {0x33475E, 0x5A708A}; night = {0x0E1624, 0x1F2D40}; break;
    case SNOWY:  day = {0x6F86A3, 0xB4C4D6}; night = {0x1B2638, 0x3A4A62}; break;
    case STORM:  day = {0x2A2145, 0x504570}; night = {0x0C0818, 0x241B3A}; break;
  }
}

static int hhmm(int h, int m) { return h * 60 + m; }

struct Theme { uint32_t top, bot; float light, glow; Kind kind; };

static Theme theme(const RenderState& s) {
  const Weather* w = s.weather;
  Kind k = (w && w->valid) ? kindOf(w->code) : CLEAR;
  Sky day, night;
  palette(k, day, night);

  // light: 0 = night, 1 = day, ramping over 40 min of twilight around sunrise/sunset
  // glow: 1 at sunrise/sunset itself, fading over 60 min -> warm horizon
  float light = (!w || !w->valid || w->isDay) ? 1.f : 0.f, glow = 0.f;
  if (s.hasTime && w && w->valid && w->sunrise >= 0 && w->sunset >= 0) {
    int now = hhmm(s.hour, s.min);
    auto ramp = [](float v) { return v < 0 ? 0.f : (v > 1 ? 1.f : v); };
    float up = ramp((now - (w->sunrise - 20)) / 40.f), down = ramp(((w->sunset + 20) - now) / 40.f);
    light = up < down ? up : down;
    auto near = [&](int t) { float d = fabsf((float)(now - t)); return ramp(1.f - d / 60.f); };
    float a = near(w->sunrise), b = near(w->sunset);
    glow = a > b ? a : b;
  }
  float warm = (k == CLEAR || k == PARTLY) ? 0.75f : (k == CLOUDY ? 0.35f : (k == SNOWY || k == FOG ? 0.3f : 0.15f));
  Theme t;
  t.kind = k;
  t.light = light;
  t.glow = glow * warm;
  t.top = Canvas::mix(night.top, day.top, light);
  t.bot = Canvas::mix(night.bot, day.bot, light);
  // golden hour: orange/pink horizon, slightly purple zenith
  t.bot = Canvas::mix(t.bot, 0xFF8A4A, t.glow);
  t.top = Canvas::mix(t.top, 0x5A3F8F, t.glow * 0.45f);
  return t;
}

// The sky colours ease towards their target so weather changes fade instead of jumping.
static float curTop[3], curBot[3];
static bool haveCur = false, settled = true;
bool skySettled() { return settled; }

static void unpack(uint32_t c, float* o) { o[0] = (c >> 16) & 255; o[1] = (c >> 8) & 255; o[2] = c & 255; }
static uint32_t packf(const float* o) { return ((uint32_t)(o[0] + 0.5f) << 16) | ((uint32_t)(o[1] + 0.5f) << 8) | (uint32_t)(o[2] + 0.5f); }

static void easeSky(const Theme& t, bool snap) {
  float tt[3], tb[3];
  unpack(t.top, tt);
  unpack(t.bot, tb);
  if (snap || !haveCur) {
    for (int i = 0; i < 3; i++) { curTop[i] = tt[i]; curBot[i] = tb[i]; }
    haveCur = true;
    settled = true;
    return;
  }
  float maxd = 0;
  for (int i = 0; i < 3; i++) {
    curTop[i] += (tt[i] - curTop[i]) * 0.3f;
    curBot[i] += (tb[i] - curBot[i]) * 0.3f;
    float d1 = fabsf(tt[i] - curTop[i]), d2 = fabsf(tb[i] - curBot[i]);
    maxd = fmaxf(maxd, fmaxf(d1, d2));
  }
  settled = maxd < 1.5f;
  if (settled) for (int i = 0; i < 3; i++) { curTop[i] = tt[i]; curBot[i] = tb[i]; }
}

// ---- sun and moon ------------------------------------------------------------------------------
static const float PI_F = 3.14159265f;
static const int HORIZON_Y = 400;

static void sunGlow(Canvas& c, float x, float y, float R, uint32_t col, float strength) {
  int x0 = (int)fmaxf(0, x - R), x1 = (int)fminf(c.w - 1, x + R), y0 = (int)fmaxf(0, y - R), y1 = (int)fminf(c.h - 1, y + R);
  for (int py = y0; py <= y1; py++)
    for (int px = x0; px <= x1; px++) {
      float dx = px + 0.5f - x, dy = py + 0.5f - y;
      float t = 1.f - sqrtf(dx * dx + dy * dy) / R;
      if (t > 0) c.blend(px, py, col, strength * t * t);
    }
}

static void drawSun(Canvas& c, float x, float y, float elev, float vis) {
  if (vis <= 0.01f) return;
  float low = 1.f - fminf(elev * 3.f, 1.f);                    // 1 near the horizon
  uint32_t col = Canvas::mix(0xFFE7A0, 0xFF8F45, low);
  sunGlow(c, x, y, 300 + 80 * low, col, 0.50f * vis);
  sunGlow(c, x, y, 120, 0xFFF6DA, 0.45f * vis);
  if (vis > 0.6f) {
    c.circle(x, y, 31, Canvas::mix(0xFFF3C8, 0xFFB868, low), 1.f);
  }
}

static double julian(int y, int m, int d, double hour) {
  if (m <= 2) { y--; m += 12; }
  int A = y / 100, B = 2 - A + A / 4;
  return floor(365.25 * (y + 4716)) + floor(30.6001 * (m + 1)) + d + B - 1524.5 + hour / 24.0;
}

// phase 0 = new, 0.5 = full
static float moonPhase(const RenderState& s) {
  double age = fmod(julian(s.year, s.mon + 1, s.mday, s.hour + s.min / 60.0) - 2451550.26, 29.530588853);
  if (age < 0) age += 29.530588853;
  return (float)(age / 29.530588853);
}

static void drawMoon(Canvas& c, float x, float y, float phase, float vis) {
  if (vis <= 0.01f) return;
  sunGlow(c, x, y, 170, 0xBFD0FF, 0.22f * vis);
  const float R = 29;
  float ct = cosf(2 * PI_F * phase);
  bool waxing = phase < 0.5f;
  for (int py = (int)(y - R - 2); py <= (int)(y + R + 2); py++)
    for (int px = (int)(x - R - 2); px <= (int)(x + R + 2); px++) {
      float dx = px + 0.5f - x, dy = py + 0.5f - y;
      float d = sqrtf(dx * dx + dy * dy);
      float disc = fminf(fmaxf(R - d + 0.5f, 0.f), 1.f);
      if (disc <= 0) continue;
      float ny = dy / R, nx = dx / R;
      float xt = ct * sqrtf(fmaxf(1 - ny * ny, 0.f));
      float edge = waxing ? (nx - xt) : (-nx - xt);       // > 0 on the lit side
      float lit = fminf(fmaxf(edge * R * 0.5f + 0.5f, 0.f), 1.f);
      float a = disc * (0.12f + 0.88f * lit) * vis;       // faint earthshine on the dark part
      c.blend(px, py, Canvas::mix(0x8FA0C8, 0xFFF3C4, lit), a);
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

// Clock geometry (shared by the base layer, which reserves nothing, and the time layer)
static const float EM = 300;
static const int CLOCK_Y = 112;

void renderBase(Canvas& c, const RenderState& s) {
  const Weather* w = s.weather;
  Font* bold = fontBold();
  Font* med = fontMedium();
  Theme th = theme(s);
  easeSky(th, s.snapSky);
  char buf[96];

  // ---- sky: deeper at the zenith, lighter and hazier towards the horizon, darker below it
  uint32_t top = packf(curTop), bot = packf(curBot);
  uint32_t cols[4] = {top, Canvas::mix(top, bot, 0.55f), bot, Canvas::mix(bot, 0x000000, 0.4f)};
  float pos[4] = {0.f, 0.42f, 0.70f, 1.f};
  c.gradientStops(cols, pos, 4);
  bool night = th.light < 0.5f;
  uint32_t hazeCol = night ? Canvas::mix(bot, 0x9FB4FF, 0.5f) : Canvas::mix(0xFFFFFF, 0xFFB070, th.glow);
  for (int dy = -150; dy <= 40; dy++) {  // horizon haze band
    float t = dy < 0 ? 1.f + dy / 150.f : 1.f - dy / 40.f;
    c.rect(0, HORIZON_Y + dy, c.w, 1, hazeCol, (night ? 0.06f : 0.13f) * t * t);
  }

  // ---- sun or moon travelling across the sky
  if (w && w->valid) {
    float vis = (th.kind == CLEAR) ? 1.f : (th.kind == PARTLY ? 0.8f : (th.kind == CLOUDY ? 0.18f : 0.08f));
    int now = hhmm(s.hour, s.min);
    bool known = s.hasTime && w->sunrise >= 0 && w->sunset >= 0 && w->sunset > w->sunrise;
    float f;  // 0..1 along the arc
    bool sunUp;
    if (known) {
      if (now >= w->sunrise && now <= w->sunset) { sunUp = true; f = (now - w->sunrise) / (float)(w->sunset - w->sunrise); }
      else {
        sunUp = false;
        int len = 24 * 60 - (w->sunset - w->sunrise);
        int since = now >= w->sunset ? now - w->sunset : now + 24 * 60 - w->sunset;
        f = since / (float)len;
      }
    } else { sunUp = w->isDay; f = 0.5f; }
    float x = 110 + f * (c.w - 220), elev = sinf(PI_F * f);
    float y = HORIZON_Y + 10 - elev * 250;
    if (sunUp) drawSun(c, x, y, elev, vis);
    else drawMoon(c, x, y, moonPhase(s), vis < 0.5f ? vis * 0.6f : vis);
  }

  // ---- date, centred like a phone lock screen
  if (s.hasTime) {
    snprintf(buf, sizeof buf, "%s %d %s", DAYS[s.wday % 7], s.mday, MONTHS[s.mon % 12]);
    c.ttf(med, centerX(c, med, buf, 40), 30, buf, 40, SOFT);
  } else {
    const char* m = "Syncing time...";
    c.ttf(med, centerX(c, med, m, 70), CLOCK_Y + 80, m, 70, SOFT);
  }

  // ---- frosted glass weather panel
  const int PY = 405;
  const float GX = 32, GY = PY - 24, GW = 960, GH = 206, GR = 30;
  for (int i = 3; i >= 1; i--)  // soft shadow
    c.roundRect(GX - i * 3, GY + 5 - i * 2, GW + i * 6, GH + i * 6, GR + i * 3, 0x000000, 0.035f);
  c.frost(GX, GY, GW, GH, GR, 0x13264A, 0.17f);
  c.roundRect(GX, GY, GW, GH * 0.5f, GR, 0xFFFFFF, 0.05f);  // faint sheen on the upper half
  c.roundRectStroke(GX + 0.5f, GY + 0.5f, GW - 1, GH - 1, GR, 1.6f, 0xFFFFFF, 0.28f);

  if (s.status) {
    c.ttf(med, centerX(c, med, s.status, 44), PY + 60, s.status, 44, SOFT);
    return;
  }
  if (!w || !w->valid) {
    const char* m = "Loading weather...";
    c.ttf(med, centerX(c, med, m, 44), PY + 60, m, 44, SOFT);
    return;
  }

  // city: centred at the top of the panel
  if (w->hasLocation && w->city[0]) c.ttf(med, centerX(c, med, w->city, 30), PY - 4, w->city, 30, SOFT);

  // left: icon + temperature (kept well inside the panel edge)
  icon(c, 152, PY + 88, 150, w->code, w->isDay);
  char tmp[16];
  snprintf(tmp, sizeof tmp, "%d\xC2\xB0", (int)lroundf(w->temp));
  c.ttf(bold, 252, PY + 40, tmp, 140, WHITE, 1.f, -0.03f);

  // right: condition + details, left-aligned at the same x and shrunk to keep a safe margin
  const int tx = 548, maxw = 930 - tx;
  const char* label = weatherLabel(w->code);
  float lem = 50;
  while (lem > 34 && Canvas::ttfWidth(bold, label, lem) > maxw) lem -= 2;
  c.ttf(bold, tx, PY + 40, label, lem, WHITE);
  snprintf(buf, sizeof buf, "Feels like %d\xC2\xB0", (int)lroundf(w->feels));
  c.ttf(med, tx, PY + 98, buf, 26, SOFT);
  snprintf(buf, sizeof buf, "Humidity %d%%  \xC2\xB7  Wind %d %s", w->humidity, (int)lroundf(w->wind),
           s.imperial ? "mph" : "km/h");
  float dem = 26;
  while (dem > 20 && Canvas::ttfWidth(med, buf, dem) > maxw) dem -= 1;
  c.ttf(med, tx, PY + 134, buf, dem, SOFT);
}

static float easeOut(float t) { t = t < 0 ? 0 : (t > 1 ? 1 : t); return 1 - (1 - t) * (1 - t) * (1 - t); }

void renderTime(Canvas& c, const RenderState& s) {
  if (!s.hasTime) return;
  Font* bold = fontBold();
  // tabular digit cells so nothing jitters when the digits change
  float cell = 0;
  for (char d = '0'; d <= '9'; d++) cell = fmaxf(cell, Canvas::advance(bold, d, EM));
  cell -= EM * 0.09f;
  float colonW = EM * 0.26f;
  float total = 4 * cell + colonW;
  float x = (c.w - total) / 2;
  float capH = Canvas::capHeight(bold, EM);
  char t[5] = {char('0' + s.hour / 10), char('0' + s.hour % 10), char('0' + s.min / 10), char('0' + s.min % 10), 0};
  float e = easeOut(s.slide);
  const float TRAVEL = 46;
  for (int i = 0; i < 4; i++) {
    float px = x + (i < 2 ? i * cell : 2 * cell + colonW + (i - 2) * cell);
    auto put = [&](char ch, float dy, float alpha) {
      if (alpha <= 0.01f) return;
      char str[2] = {ch, 0};
      float adv = Canvas::advance(bold, ch, EM);
      c.ttf(bold, (int)(px + (cell - adv) / 2), CLOCK_Y + (int)dy, str, EM, WHITE, alpha);
    };
    if (s.slide < 1 && s.prevTime[0] && s.prevTime[i] != t[i]) {
      put(s.prevTime[i], -e * TRAVEL, 1 - e);       // old digit rises and fades
      put(t[i], (1 - e) * TRAVEL, e);               // new digit rises into place
    } else {
      put(t[i], 0, 1.f);
    }
  }
  float cx = x + 2 * cell + colonW / 2, r = EM * 0.032f;
  float pulse = 0.35f + 0.65f * (0.5f + 0.5f * cosf(s.subsec * 2 * PI_F));
  c.circle(cx, CLOCK_Y + capH * 0.30f, r, WHITE, pulse);
  c.circle(cx, CLOCK_Y + capH * 0.70f, r, WHITE, pulse);
}

void renderClock(Canvas& c, const RenderState& s) {
  renderBase(c, s);
  renderTime(c, s);
}
