#include <string>
// Host-side preview: renders sample screens to PPM so the UI can be checked without hardware.
//   g++ -O2 -std=c++17 -Isrc host/preview.cpp src/gfx.cpp src/render.cpp -o host/out/preview
#include <stdio.h>
#include <stdlib.h>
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
  struct Case { const char* name; int code; bool day; float t; const char* city; int h, m, s; } cases[] = {
    {"clear_day", 0, true, 21.4f, "Stockholm", 14, 37, 20},
    {"clear_night", 0, false, -3.2f, "Göteborg", 23, 5, 3},
    {"partly", 2, true, 12.0f, "Oslo", 8, 59, 41},
    {"cloudy", 3, true, 9.0f, "Malmö", 12, 0, 1},
    {"fog", 45, true, 3.0f, "London", 7, 21, 30},
    {"rain", 63, true, 14.0f, "Bergen", 18, 42, 12},
    {"snow", 75, false, -12.0f, "Kiruna", 1, 15, 58},
    {"storm2", 96, true, -12.0f, "Göteborg", 11, 48, 33},
    {"storm", 95, true, 28.0f, "Rome", 11, 48, 33},
    {"sunset", 0, true, 6.0f, "Stockholm", 15, 4, 10},
    {"evening", 0, false, 4.0f, "Stockholm", 17, 30, 10},
    {"late", 2, false, 1.0f, "Stockholm", 22, 40, 10},
  };
  for (auto& k : cases) {
    Weather w; w.sunrise = 8 * 60 + 41; w.sunset = 15 * 60 + 2; w.valid = true; w.hasLocation = true; w.code = k.code; w.isDay = k.day; w.temp = k.t;
    w.feels = k.t - 2; w.humidity = 78; w.wind = 14;
    strcpy(w.city, k.city);
    w.rainState = k.code >= 51 ? 3 : (k.code == 2 ? 2 : 1); w.rainIn = k.code == 2 ? 40 : 25; w.rainFetchMin = k.h * 60 + k.m; w.rainIsSnow = k.t <= 0.5f;
    w.windDir = 250; w.fcount = 5; int fc[5] = {k.code, 2, 63, 3, 0}; for (int d = 0; d < 5; d++) { w.fday[d].code = fc[d]; w.fday[d].hi = k.t + 3 - d; w.fday[d].lo = k.t - 4 - d; }
    RenderState s; s.sv = getenv("EN") == nullptr; s.snapSky = true; s.hasTime = true; s.hour = k.h; s.min = k.m; s.sec = k.s; s.wday = 4; s.mday = 25; s.mon = 11;
    s.weather = &w;
    renderClock(c, s);
    char path[256]; snprintf(path, sizeof path, "%s/%s.ppm", dir, k.name);
    save(c, path);
  }
  {  // special states: sunset moment, on-the-hour shine, screensaver
    Weather w; w.sunrise = 8 * 60 + 41; w.sunset = 15 * 60 + 2; w.valid = true; w.hasLocation = true; w.code = 0; w.isDay = true; w.temp = 6; w.feels = 3; w.humidity = 70; w.wind = 9;
    strcpy(w.city, "Stockholm"); w.windDir = 250; w.fcount = 5; for (int d = 0; d < 5; d++) { w.fday[d].code = d == 2 ? 63 : 0; w.fday[d].hi = 7 - d; w.fday[d].lo = 1 - d; }
    w.rainState = 1;
    RenderState s; s.sv = getenv("EN") == nullptr; s.snapSky = true; s.hasTime = true; s.wday = 4; s.mday = 25; s.mon = 11; s.weather = &w;
    s.hour = 15; s.min = 2; s.sec = 30; renderClock(c, s); save(c, (std::string(dir) + "/sunset_moment.ppm").c_str());
    s.hour = 16; s.min = 0; s.sec = 1; s.slide = 0.35f; strcpy(s.prevTime, "1559"); s.hourFx = 0.3f; renderClock(c, s); save(c, (std::string(dir) + "/hour.ppm").c_str());
    s.slide = 1; s.hourFx = 1; s.hour = 14; s.min = 37; s.saver = true; s.snapSky = true; renderClock(c, s); save(c, (std::string(dir) + "/saver.ppm").c_str());
    Canvas::dimQ = 256;
  }
  Weather none; RenderState s; s.sv = getenv("EN") == nullptr; s.snapSky = true; s.status = "Connecting to WiFi..."; s.weather = &none; renderClock(c, s);
  char path[256]; snprintf(path, sizeof path, "%s/status.ppm", dir); save(c, path);
  return 0;
}
