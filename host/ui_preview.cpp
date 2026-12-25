// Host test + preview of the on-screen WiFi setup.
//   g++ -O2 -std=c++17 -Isrc host/ui_preview.cpp src/setup_ui.cpp src/gfx.cpp src/font_bold.cpp src/font_medium.cpp -o host/out/ui_preview
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <vector>
#include "setup_ui.h"

static void save(const Canvas& c, const char* name) {
  FILE* f = fopen(name, "wb");
  fprintf(f, "P6\n%d %d\n255\n", c.w, c.h);
  for (int i = 0; i < c.w * c.h; i++) {
    uint16_t p = c.px[i];
    fputc((p >> 8) & 0xF8, f); fputc((p >> 3) & 0xFC, f); fputc((p << 3) & 0xF8, f);
  }
  fclose(f);
}

static void tap(SetupUI& ui, int x, int y) { ui.onTouch(x, y, true); ui.onTouch(x, y, false); }
static void type(SetupUI& ui, const char* s) {
  for (; *s; s++) {
    int x, y;
    assert(ui.findChar(*s, x, y));
    tap(ui, x, y);
  }
}

int main(int argc, char** argv) {
  const char* dir = argc > 1 ? argv[1] : ".";
  std::vector<uint16_t> buf(1024 * 600);
  Canvas c{buf.data(), 1024, 600};
  char path[256];

  SetupUI ui;
  ui.reset(true);
  NetEntry nets[] = {{"Home-5G", -48, true}, {"Telia-2F9A21", -62, true}, {"CoffeeShop Guest", -71, false},
                     {"Göteborg Energi", -80, true}, {"AndroidAP", -85, true}, {"Hidden?", -88, true}, {"Extra", -90, true}};
  ui.setNetworks(nets, 7);
  ui.draw(c); snprintf(path, sizeof path, "%s/ui_list.ppm", dir); save(c, path);

  tap(ui, 300, 100 + 72 + 20);  // second row: Telia-2F9A21
  assert(strcmp(ui.ssid, "Telia-2F9A21") == 0 && !ui.connectRequested);
  type(ui, "hunter2");
  tap(ui, 900, 200 + 4 * 76 + 30);  // Connect with a 7-char password: rejected
  assert(!ui.connectRequested);
  ui.draw(c); snprintf(path, sizeof path, "%s/ui_error.ppm", dir); save(c, path);

  tap(ui, 60, 200 + 3 * 76 + 30);   // Aa (shift): next letter is upper case, then back to lower
  type(ui, "W");
  tap(ui, 60, 200 + 4 * 76 + 30);   // 123#
  type(ui, "!");
  ui.draw(c); snprintf(path, sizeof path, "%s/ui_symbols.ppm", dir); save(c, path);
  tap(ui, 60, 200 + 3 * 76 + 30);   // abc
  type(ui, "x");
  assert(ui.connectRequested == false);
  tap(ui, 900, 200 + 4 * 76 + 30);  // Connect: "hunter2W!x" is 10 chars
  assert(ui.connectRequested);
  assert(strcmp(ui.pass, "hunter2W!x") == 0);
  ui.draw(c); snprintf(path, sizeof path, "%s/ui_keyboard.ppm", dir); save(c, path);

  // hidden network: name then password
  SetupUI u2; u2.reset(false); u2.setNetworks(nets, 7);
  tap(u2, 400, 550);  // "Other network"
  type(u2, "cabin");
  tap(u2, 900, 200 + 4 * 76 + 30);  // Next
  assert(strcmp(u2.ssid, "cabin") == 0);
  type(u2, "password1");
  tap(u2, 900, 200 + 4 * 76 + 30);
  assert(u2.connectRequested && strcmp(u2.pass, "password1") == 0);

  // open network connects straight away
  SetupUI u3; u3.reset(false); u3.setNetworks(nets, 7);
  tap(u3, 300, 100 + 2 * 72 + 20);
  assert(u3.connectRequested && strcmp(u3.ssid, "CoffeeShop Guest") == 0 && u3.pass[0] == 0);

  u3.showBusy("Connecting to CoffeeShop Guest...");
  u3.draw(c); snprintf(path, sizeof path, "%s/ui_busy.ppm", dir); save(c, path);
  printf("all UI tests passed\n");
  return 0;
}
