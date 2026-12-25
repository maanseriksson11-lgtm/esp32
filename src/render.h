#pragma once
#include "gfx.h"
#include "weather_types.h"

struct RenderState {
  bool hasTime = false;
  int hour = 0, min = 0, sec = 0;
  int wday = 0;   // 0 = Sunday
  int mday = 1, mon = 0;  // mon 0..11
  const Weather* weather = nullptr;
  bool imperial = false;
  const char* status = nullptr;  // if set: show this message instead of the weather panel
};

void renderClock(Canvas& c, const RenderState& s);
