#pragma once
#include "gfx.h"
#include "weather_types.h"

struct Rect { int x, y, w, h; };
// Bento layout (1024x600): time tile + weather tile on top, four stat tiles below.
constexpr Rect TILE_TIME{32, 32, 620, 336};
constexpr Rect TILE_WEATHER{668, 32, 324, 336};

struct RenderState {
  bool hasTime = false;
  int hour = 0, min = 0, sec = 0;
  int wday = 0;   // 0 = Sunday
  int mday = 1, mon = 0;  // mon 0..11
  const Weather* weather = nullptr;
  bool imperial = false;
  bool sv = true;            // Swedish text (always on; false gives the English version)
  int year = 2026;
  float subsec = 0;          // 0..1 position inside the current second (colon pulse)
  char prevTime[5] = "";     // previous HHMM digits, for the minute-change slide
  float slide = 1;           // 0..1 progress of the slide; 1 = finished
  bool snapSky = false;      // jump straight to the target sky colours (no easing)
  bool saver = false;        // screensaver: only the big, dimmed clock
  float hourFx = 1;          // 0..1 progress of the on-the-hour shine (1 = idle)
  const char* status = nullptr;  // if set: show this message instead of the weather panel
};

// The screen is drawn in two layers so the (cheap) time layer can animate every frame:
//   renderBase: page, tiles, weather and stats  (call about once a minute)
//   renderTime: the big digits and colon, with slide transition (call every frame)
void renderBase(Canvas& c, const RenderState& s);
void renderTime(Canvas& c, const RenderState& s);
bool skySettled();  // false while the sky colours are still easing towards their target
void renderClock(Canvas& c, const RenderState& s);  // both layers

// True from sunrise until just after sunset (decided from the clock, not from the last weather fetch).
bool renderIsDay(const RenderState& s);
