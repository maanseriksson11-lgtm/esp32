// Renders animation frames over the static clock screen for review.
//   g++ -O2 -std=c++17 -Isrc host/anim_preview.cpp src/anim.cpp src/gfx.cpp src/render.cpp src/font_bold.cpp src/font_medium.cpp -o host/out/anim_preview
#include <stdio.h>
#include <string.h>
#include <vector>
#include "anim.h"
#include "render.h"

static void save(const Canvas& c, const char* name) {
  FILE* f = fopen(name, "wb");
  fprintf(f, "P6\n%d %d\n255\n", c.w, c.h);
  for (int i = 0; i < c.w * c.h; i++) {
    uint16_t p = c.px[i];
    fputc((p >> 8) & 0xF8, f); fputc((p >> 3) & 0xFC, f); fputc((p << 3) & 0xF8, f);
  }
  fclose(f);
}

int main(int argc, char** argv) {
  const char* dir = argc > 1 ? argv[1] : ".";
  std::vector<uint16_t> a(1024 * 600), b(1024 * 600);
  Canvas stat{a.data(), 1024, 600}, frame{b.data(), 1024, 600};
  struct Case { const char* name; int code; bool day; int h; } cases[] = {
    {"fx_rain", 63, true, 12}, {"fx_snow", 73, true, 11}, {"fx_rain_n", 63, false, 20}, {"fx_snow_n", 73, false, 21}, {"fx_storm", 95, true, 11},
    {"fx_cloudy", 3, true, 12}, {"fx_night", 0, false, 23}, {"fx_fog", 45, true, 7}, {"fx_sun", 0, true, 13}, {"fx_partly", 2, true, 9},
  };
  for (auto& k : cases) {
    Weather w; w.sunrise = 8 * 60 + 41; w.sunset = 15 * 60 + 2; w.valid = true; w.hasLocation = true;
    w.code = k.code; w.isDay = k.day; w.temp = 8; w.feels = 5; w.humidity = 80; w.wind = 14;
    strcpy(w.city, "Stockholm");
    bool snowy = k.code == 73; if (snowy) w.temp = -4, w.feels = -9;
    w.windDir = 250; w.fcount = 5; for (int d = 0; d < 5; d++) { w.fday[d].code = snowy ? (d % 2 ? 71 : 73) : (d % 2 ? 3 : 63); w.fday[d].hi = w.temp + 2 - d; w.fday[d].lo = w.temp - 4 - d; }
    w.rainState = k.code >= 51 && k.code < 90 ? 3 : 1; w.rainIn = 35; w.rainFetchMin = k.h * 60 + 24; w.rainIsSnow = snowy;
    RenderState s; s.snapSky = true; s.hasTime = true; s.hour = k.h; s.min = 24; s.sec = 10; s.wday = 4; s.mday = 25; s.mon = 11; s.weather = &w;
    renderClock(stat, s);
    WeatherFX fx;
    fx.setArea(TILE_WEATHER.x, TILE_WEATHER.y, TILE_WEATHER.w, TILE_WEATHER.h);
    fx.configure(fxKindOf(k.code), k.day, k.code == 65 || k.code == 75);
    for (int i = 0; i < 100; i++) fx.update(1 / 30.f);
    memcpy(frame.px, stat.px, 1024 * 600 * 2);
    fx.draw(frame);
    char path[256]; snprintf(path, sizeof path, "%s/%s.ppm", dir, k.name); save(frame, path);
  }
  return 0;
}
