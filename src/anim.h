#pragma once
// Weather animation drawn on top of the (static) rendered clock screen: rain, snow, lightning,
// drifting clouds, fog, twinkling stars. Portable (host-previewable).
#include "gfx.h"

enum FxKind { FX_NONE, FX_CLEAR, FX_PARTLY, FX_CLOUDY, FX_FOG, FX_RAIN, FX_SNOW, FX_STORM };

FxKind fxKindOf(int wmoCode);

class WeatherFX {
 public:
  // The animation lives inside this rectangle (everything is clipped to it).
  void setArea(int x, int y, int w, int h) { ox_ = x; oy_ = y; aw_ = (float)w; ah_ = (float)h; }
  void configure(FxKind kind, bool isDay, bool heavy);
  void update(float dt);
  void draw(Canvas& c);

 private:
  struct P { float x, y, vx, vy, r, a, ph, f; };
  static constexpr int MAXP = 260;
  P p_[MAXP];
  int n_ = 0;
  FxKind kind_ = FX_NONE;
  bool day_ = true;
  float ox_ = 0, oy_ = 0, aw_ = 1024, ah_ = 600;
  float t_ = 0;
  uint32_t seed_ = 12345;
  // lightning
  float nextBolt_ = 4, flash_ = 0, boltX_ = 0;
  void drawInner(Canvas& c);
  float rnd();                 // 0..1
  float rnd(float a, float b) { return a + (b - a) * rnd(); }
};
