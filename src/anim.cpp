#include "anim.h"
#include <math.h>

FxKind fxKindOf(int c) {
  if (c == 0) return FX_CLEAR;
  if (c <= 2) return FX_PARTLY;
  if (c == 3) return FX_CLOUDY;
  if (c == 45 || c == 48) return FX_FOG;
  if ((c >= 51 && c <= 67) || (c >= 80 && c <= 82)) return FX_RAIN;
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return FX_SNOW;
  if (c >= 95) return FX_STORM;
  return FX_CLOUDY;
}

float WeatherFX::rnd() {
  seed_ ^= seed_ << 13; seed_ ^= seed_ >> 17; seed_ ^= seed_ << 5;  // xorshift32
  return (seed_ & 0xFFFFFF) / 16777216.f;
}


// One soft cloud = union of a pill and two circles, drawn with max-coverage (no darker overlaps) and
// without sqrt: coverage ~ (r^2 - d^2) / (2r) + 0.5 is a good 1px-soft edge approximation.
static void blob(Canvas& c, float cx, float cy, float s, uint32_t col, float a) {
  const float r1 = 36 * s, r2 = 44 * s, r3 = 56 * s;
  const float c2x = cx - 30 * s, c2y = cy + 2 * s, c3x = cx + 28 * s, c3y = cy - 16 * s;
  const float px0 = cx - 70 * s, px1 = cx + 70 * s, py = cy + 24 * s;
  int x0 = (int)(cx - 100 * s), x1 = (int)(cx + 100 * s), y0 = (int)(cy - 72 * s), y1 = (int)(cy + 60 * s);
  auto cov = [](float r, float d2) { float v = (r * r - d2) / (2 * r) + 0.5f; return v < 0 ? 0.f : (v > 1 ? 1.f : v); };
  for (int y = y0; y <= y1; y++) {
    if (y < 0 || y >= c.h) continue;
    float fy = y + 0.5f;
    for (int x = x0; x <= x1; x++) {
      if (x < 0 || x >= c.w) continue;
      float fx = x + 0.5f;
      float qx = fx < px0 ? px0 : (fx > px1 ? px1 : fx);
      float m = cov(r1, (fx - qx) * (fx - qx) + (fy - py) * (fy - py));
      float v = cov(r2, (fx - c2x) * (fx - c2x) + (fy - c2y) * (fy - c2y));
      if (v > m) m = v;
      v = cov(r3, (fx - c3x) * (fx - c3x) + (fy - c3y) * (fy - c3y));
      if (v > m) m = v;
      if (m > 0.004f) c.blend(x, y, col, a * m);
    }
  }
}

void WeatherFX::configure(FxKind kind, bool isDay, bool heavy) {
  const float W = aw_, H = ah_, dens = fminf(1.f, (W * H) / (1024.f * 600.f) * 2.6f);  // particle density scales with area
  kind_ = kind;
  day_ = isDay;
  n_ = 0;
  t_ = 0;
  flash_ = 0;
  nextBolt_ = rnd(3, 7);
  auto add = [&](P p) { if (n_ < MAXP) p_[n_++] = p; };
  switch (kind) {
    case FX_RAIN: case FX_STORM: {
      int n = (int)(((kind == FX_STORM || heavy) ? 220 : 130) * dens) + 8;
      for (int i = 0; i < n; i++) {
        float vy = rnd(900, 1500);
        add({rnd(-180, W + 40), rnd(0, H), vy * 0.13f, vy, 0, rnd(0.22f, 0.5f), 0, 0});
      }
      break;
    }
    case FX_SNOW:
      for (int i = 0; i < (int)((heavy ? 200 : 130) * dens) + 8; i++)
        add({rnd(0, W), rnd(0, H), 0, rnd(35, 110), rnd(1.8f, 4.6f), rnd(0.45f, 0.9f), rnd(0, 6.28f), rnd(0.4f, 1.2f)});
      break;
    case FX_CLOUDY: case FX_PARTLY: {
      int n = kind == FX_CLOUDY ? 5 : 3;  // x, y, vx, scale
      for (int i = 0; i < n; i++)
        add({rnd(-120, W), 30 + rnd(0, H * 0.55f), rnd(8, 20), rnd(0.45f, 0.8f), 0, 0, 0, 0});
      break;
    }
    case FX_FOG:
      for (int i = 0; i < 6; i++) add({rnd(-300, W), 30 + i * (H / 6.5f), rnd(10, 24), 0, 0, 0, 0, 0});
      break;
    case FX_CLEAR:
      if (!day_)
        for (int i = 0; i < (int)(70 * dens) + 6; i++) add({rnd(0, W), rnd(0, H * 0.72f), 0, 0, rnd(0.8f, 1.9f), 0, rnd(0, 6.28f), rnd(0.5f, 1.8f)});
      break;
    default: break;
  }
  if (kind == FX_PARTLY && !day_)
    for (int i = 0; i < (int)(40 * dens) + 5; i++) add({rnd(0, W), rnd(0, H * 0.7f), 0, 0, rnd(0.8f, 1.7f), 0, rnd(0, 6.28f), rnd(0.5f, 1.8f)});
}

void WeatherFX::update(float dt) {
  const float W = aw_, H = ah_;
  if (dt > 0.2f) dt = 0.2f;
  t_ += dt;
  for (int i = 0; i < n_; i++) {
    P& p = p_[i];
    switch (kind_) {
      case FX_RAIN: case FX_STORM:
        p.x += p.vx * dt; p.y += p.vy * dt;
        if (p.y > H + 60) { p.y = -60; p.x = rnd(-180, W + 40); }
        break;
      case FX_SNOW:
        p.y += p.vy * dt;
        p.x += (14 + p.vy * 0.22f) * dt;  // drifts to the right
        if (p.x > W + 20) p.x -= W + 40;
        if (p.y > H + 10) { p.y = -10; p.x = rnd(-60, W); }
        break;
      case FX_CLOUDY: case FX_PARTLY:
        if (p.vx > 0 && p.vy > 0) { p.x += p.vx * dt; if (p.x > W + 150) p.x = -200; }
        break;
      case FX_FOG:
        p.x += p.vx * dt;
        if (p.x > W + 100) p.x = -450;
        break;
      default: break;
    }
  }
  if (kind_ == FX_STORM) {
    flash_ -= dt * 2.6f;
    if (flash_ < 0) flash_ = 0;
    nextBolt_ -= dt;
    if (nextBolt_ <= 0) { flash_ = 1; boltX_ = rnd(W * 0.2f, W * 0.8f); nextBolt_ = rnd(4, 10); }
  }
}

void WeatherFX::draw(Canvas& c) {
  if (kind_ == FX_NONE) return;
  c.setClip((int)ox_ + 6, (int)oy_ + 6, (int)(ox_ + aw_) - 6, (int)(oy_ + ah_) - 6);
  drawInner(c);
  c.clearClip();
}

void WeatherFX::drawInner(Canvas& c) {
  const float OX = ox_, OY = oy_;
  if (day_ && (kind_ == FX_CLEAR || kind_ == FX_PARTLY)) {
    // slowly turning shafts of light from the sun in the corner
    float sx = OX + aw_ - (kind_ == FX_CLEAR ? 88 : 106), sy = OY + (kind_ == FX_CLEAR ? 132 : 116);
    for (int i = 0; i < 4; i++) {
      float ang = t_ * 0.05f + i * 1.5708f + 0.5f, dx = cosf(ang), dy = sinf(ang);
      float a = 0.045f + 0.02f * sinf(t_ * 0.6f + i * 1.7f);
      c.capsule(sx + dx * 60, sy + dy * 60, sx + dx * 320, sy + dy * 320, 20, 0xFFF3CC, a);   // soft outer glow of the beam
      c.capsule(sx + dx * 60, sy + dy * 60, sx + dx * 320, sy + dy * 320, 8, 0xFFF3CC, a * 1.3f);  // brighter core
    }
  }
  switch (kind_) {
    case FX_RAIN: case FX_STORM:
      for (int i = 0; i < n_; i++) {
        const P& p = p_[i];
        c.capsule(OX + p.x, OY + p.y, OX + p.x + p.vx * 0.03f, OY + p.y + p.vy * 0.03f, 1.1f, 0xC8DEFF, p.a);
      }
      if (kind_ == FX_STORM && flash_ > 0) {
        float f = flash_ > 0.7f ? 1.f : flash_ / 0.7f;  // hold, then fade
        // jagged bolt from the top
        float x = OX + boltX_, y = OY;
        for (int s = 0; s < 9; s++) {
          float nx = x + (((s * 7919) % 11) - 5) * 9.f, ny = y + 58;
          c.capsule(x, y, nx, ny, 2.2f, 0xFFFFFF, f * 0.9f);
          x = nx; y = ny;
        }
        c.rect((int)OX, (int)OY, (int)aw_, (int)ah_, 0xDCE6FF, 0.22f * f);
      }
      break;
    case FX_SNOW:
      for (int i = 0; i < n_; i++) {
        const P& p = p_[i];
        c.circle(OX + p.x + sinf(t_ * p.f + p.ph) * 14, OY + p.y, p.r, 0xFFFFFF, p.a);
      }
      break;
    case FX_CLOUDY: case FX_PARTLY: {
      uint32_t col = day_ ? 0xFFFFFF : 0x9AA8C8;
      float a = day_ ? 0.09f : 0.07f;
      for (int i = 0; i < n_; i++) {
        const P& p = p_[i];
        if (!(p.vx > 0 && p.vy > 0)) continue;
        blob(c, OX + p.x, OY + p.y, p.vy, col, a);
      }
      if (kind_ == FX_PARTLY && !day_) goto stars;
      break;
    }
    case FX_FOG:
      for (int i = 0; i < n_; i++) {
        const P& p = p_[i];
        c.capsule(OX + p.x, OY + p.y, OX + p.x + 360, OY + p.y, 30, 0xE6ECF4, 0.07f);
      }
      break;
    case FX_CLEAR:
    stars:
      for (int i = 0; i < n_; i++) {
        const P& p = p_[i];
        if (p.r <= 0 || p.vx != 0 || p.vy != 0) continue;
        float tw = 0.5f + 0.5f * sinf(t_ * p.f * 2 + p.ph);
        c.circle(OX + p.x, OY + p.y, p.r, 0xFFFFFF, 0.25f + 0.65f * tw);
      }
      break;
    default: break;
  }
}
