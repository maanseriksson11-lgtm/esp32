// Previews the minute-change slide and the sun/moon path over a day.
//   g++ -O2 -std=c++17 -Isrc host/time_preview.cpp src/gfx.cpp src/render.cpp src/font_bold.cpp src/font_medium.cpp -o host/out/time_preview
#include <stdio.h>
#include <string.h>
#include <vector>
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
  std::vector<uint16_t> buf(1024 * 600);
  Canvas c{buf.data(), 1024, 600};
  char path[256];
  Weather w; w.valid = w.hasLocation = true; w.code = 0; w.temp = 21; w.feels = 20; w.humidity = 50; w.wind = 9;
  w.sunrise = 6 * 60; w.sunset = 20 * 60; strcpy(w.city, "Stockholm");

  // slide: 14:37 -> 14:38 at 0%, 40%, 100%
  float slides[3] = {0.05f, 0.4f, 1.0f};
  for (int i = 0; i < 3; i++) {
    w.isDay = true;
    RenderState s; s.snapSky = true; s.hasTime = true; s.hour = 14; s.min = 38; s.wday = 4; s.mday = 25; s.mon = 11; s.weather = &w;
    strcpy(s.prevTime, "1437"); s.slide = slides[i]; s.subsec = 0.3f;
    renderBase(c, s); renderTime(c, s);
    snprintf(path, sizeof path, "%s/slide%d.ppm", dir, i); save(c, path);
  }
  // sun/moon path at several hours
  int hours[6] = {5, 7, 10, 13, 17, 22};
  for (int i = 0; i < 6; i++) {
    int h = hours[i];
    w.isDay = h >= 6 && h < 20;
    RenderState s; s.snapSky = true; s.hasTime = true; s.hour = h; s.min = 0; s.wday = 4; s.mday = 25; s.mon = 11; s.year = 2026; s.weather = &w;
    renderClock(c, s);
    snprintf(path, sizeof path, "%s/day%d.ppm", dir, i); save(c, path);
  }
  return 0;
}
