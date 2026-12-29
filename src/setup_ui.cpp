#include "setup_ui.h"
#include <stdio.h>
#include <string.h>

static const uint32_t BG_TOP = 0x181818, BG_BOT = 0x0F0F0F, WHITE = 0xF4F7FB, SOFT = 0xA9B8CC,
                      KEY = 0x2A2A2A, KEY_SPECIAL = 0x1E1E1E, KEY_DOWN = 0x4A4A4A, ACCENT = 0xFFC83D,
                      ERR = 0xFF9A8A;

static const int ROWS_PER_PAGE = 6;

void SetupUI::reset(bool canCancel) {
  screen_ = LIST;
  canCancel_ = canCancel;
  page_ = 0;
  pressed_ = -1;
  msg_[0] = 0;
  text_[0] = 0;
  layer_ = 0;
  showPw_ = false;
}

void SetupUI::setNetworks(const NetEntry* n, int count) {
  nNets_ = count > 32 ? 32 : count;
  for (int i = 0; i < nNets_; i++) nets_[i] = n[i];
  if (page_ * ROWS_PER_PAGE >= nNets_) page_ = 0;
}

void SetupUI::showBusy(const char* msg) {
  screen_ = BUSY;
  snprintf(msg_, sizeof msg_, "%s", msg);
}

void SetupUI::showError(const char* msg) {
  screen_ = KEYBOARD;
  editingSsid_ = false;
  snprintf(msg_, sizeof msg_, "%s", msg);
  msgError_ = true;
}

// ---- layout ----------------------------------------------------------------------------------
struct KeyDef { float w; uint8_t kind; char ch; };

int SetupUI::layout(Widget* out, int cap) {
  int n = 0;
  auto add = [&](int x, int y, int w, int h, uint8_t kind, char ch, const char* label, int idx = 0) {
    if (n >= cap) return;
    Widget& k = out[n++];
    k.x = x; k.y = y; k.w = w; k.h = h; k.kind = kind; k.ch = ch; k.idx = idx;
    snprintf(k.label, sizeof k.label, "%s", label);
  };

  if (screen_ == LIST) {
    int first = page_ * ROWS_PER_PAGE;
    for (int i = 0; i < ROWS_PER_PAGE && first + i < nNets_; i++)
      add(40, 100 + i * 70, 944, 62, W_NET, 0, nets_[first + i].ssid, first + i);
    int x = 40;
    add(x, 536, 200, 52, W_RESCAN, 0, scanning_ ? "Scanning..." : "Rescan"); x += 216;
    add(x, 536, 290, 52, W_OTHER, 0, "Other network"); x += 306;
    if (nNets_ > ROWS_PER_PAGE) { add(x, 536, 150, 52, W_MORE, 0, "More"); x += 166; }
    if (canCancel_) add(984 - 200, 536, 200, 52, W_CANCEL, 0, "Cancel");
    return n;
  }
  if (screen_ == BUSY) return 0;

  // keyboard
  add(40, 22, 130, 52, W_BACK, 0, "Back");
  if (!editingSsid_) add(856, 90, 128, 64, W_SHOW, 0, showPw_ ? "Hide" : "Show");

  static const char* L0 = "1234567890";
  static const char* R1[3] = {"qwertyuiop", "QWERTYUIOP", "!@#$%^&*()"};
  static const char* R2[3] = {"asdfghjkl", "ASDFGHJKL", "-_=+[]{}\\|"};
  static const char* R3[3] = {"zxcvbnm", "ZXCVBNM", ";:'\",?/"};
  const float GAP = 8, AVAIL = 976;
  const int KH = 70, Y0 = 200, PITCH = 76;

  auto row = [&](int r, const KeyDef* defs, int nd) {
    float wsum = 0;
    for (int i = 0; i < nd; i++) wsum += defs[i].w;
    float unit = (AVAIL - GAP * (nd - 1)) / wsum;
    float x = 24;
    for (int i = 0; i < nd; i++) {
      const KeyDef& d = defs[i];
      float w = d.w * unit;
      if (d.kind != 255) {
        char lab[2] = {d.ch, 0};
        const char* label = lab;
        if (d.kind == K_SHIFT) label = layer_ == 2 ? "abc" : "Aa";
        else if (d.kind == K_BACKSP) label = "Del";
        else if (d.kind == K_SYM) label = layer_ == 2 ? "abc" : "123#";
        else if (d.kind == K_SPACE) label = "space";
        else if (d.kind == K_ENTER) label = editingSsid_ ? "Next" : "Connect";
        add((int)x, Y0 + r * PITCH, (int)w, KH, d.kind, d.ch, label);
      }
      x += w + GAP;
    }
  };
  auto chars = [&](const char* s, KeyDef* d, int& k, float pad) {
    if (pad > 0) d[k++] = {pad, 255, 0};
    for (; *s; s++) d[k++] = {1, K_CHAR, *s};
    if (pad > 0) d[k++] = {pad, 255, 0};
  };
  KeyDef d[16];
  int k = 0;
  chars(L0, d, k, 0); row(0, d, k);
  k = 0; chars(R1[layer_], d, k, 0); row(1, d, k);
  k = 0; chars(R2[layer_], d, k, layer_ == 2 ? 0 : 0.5f); row(2, d, k);
  k = 0; d[k++] = {1.5f, K_SHIFT, 0}; chars(R3[layer_], d, k, 0); d[k++] = {1.5f, K_BACKSP, 0}; row(3, d, k);
  k = 0;
  d[k++] = {1.6f, K_SYM, 0};
  d[k++] = {5.4f, K_SPACE, ' '};
  d[k++] = {1, K_CHAR, '.'};
  d[k++] = {2, K_ENTER, 0};
  row(4, d, k);
  return n;
}

int SetupUI::hit(int x, int y) {
  Widget* w = wbuf_;  // shared buffer: a local array would use 5 KB of the 8 KB loop stack
  int n = layout(w, 96);
  for (int i = 0; i < n; i++)
    if (x >= w[i].x && x < w[i].x + w[i].w && y >= w[i].y && y < w[i].y + w[i].h) return i;
  return -1;
}

bool SetupUI::findChar(char ch, int& x, int& y) {
  Widget* w = wbuf_;  // shared buffer: a local array would use 5 KB of the 8 KB loop stack
  int n = layout(w, 96);
  for (int i = 0; i < n; i++)
    if (w[i].kind == K_CHAR && w[i].ch == ch) { x = w[i].x + w[i].w / 2; y = w[i].y + w[i].h / 2; return true; }
  return false;
}

// ---- input -----------------------------------------------------------------------------------
void SetupUI::typeChar(char ch) {
  size_t n = strlen(text_);
  if (n + 1 < (editingSsid_ ? sizeof ssid : sizeof pass)) { text_[n] = ch; text_[n + 1] = 0; }
  msg_[0] = 0;
  if (layer_ == 1) layer_ = 0;  // one-shot shift
}

void SetupUI::press(const Widget& w) {
  switch (w.kind) {
    case K_CHAR: typeChar(w.ch); break;
    case K_SPACE: typeChar(' '); break;
    case K_SHIFT: layer_ = layer_ == 0 ? 1 : 0; break;
    case K_SYM: layer_ = layer_ == 2 ? 0 : 2; break;
    case K_BACKSP: { size_t n = strlen(text_); if (n) text_[n - 1] = 0; msg_[0] = 0; break; }
    case K_ENTER:
      if (editingSsid_) {
        if (!text_[0]) { snprintf(msg_, sizeof msg_, "Enter the network name"); msgError_ = true; break; }
        snprintf(ssid, sizeof ssid, "%s", text_);
        editingSsid_ = false;
        text_[0] = 0;
        msg_[0] = 0;
        layer_ = 0;
      } else {
        size_t n = strlen(text_);
        if (n > 0 && n < 8) { snprintf(msg_, sizeof msg_, "WiFi passwords are at least 8 characters"); msgError_ = true; break; }
        snprintf(pass, sizeof pass, "%s", text_);
        connectRequested = true;
      }
      break;
    case W_NET: {
      const NetEntry& e = nets_[w.idx];
      snprintf(ssid, sizeof ssid, "%s", e.ssid);
      pass[0] = 0;
      if (e.secure) {
        screen_ = KEYBOARD; editingSsid_ = false; text_[0] = 0; msg_[0] = 0; layer_ = 0; showPw_ = false;
        keyboardOpened = true;
      } else {
        connectRequested = true;
      }
      break;
    }
    case W_OTHER: screen_ = KEYBOARD; editingSsid_ = true; text_[0] = 0; msg_[0] = 0; layer_ = 0; showPw_ = true; break;
    case W_RESCAN: rescanRequested = true; break;
    case W_CANCEL: cancelRequested = true; break;
    case W_MORE: page_ = ((page_ + 1) * ROWS_PER_PAGE >= nNets_) ? 0 : page_ + 1; break;
    case W_SHOW: showPw_ = !showPw_; break;
    case W_BACK: screen_ = LIST; msg_[0] = 0; break;
  }
}

bool SetupUI::onTouch(int x, int y, bool down) {
  if (screen_ == BUSY) return false;
  int h = hit(x, y);
  if (down) {
    bool changed = h != pressed_;
    pressed_ = h;
    return changed;
  }
  bool fire = h >= 0 && h == pressed_;
  pressed_ = -1;
  if (fire) {
    Widget* w = wbuf_;  // shared buffer: a local array would use 5 KB of the 8 KB loop stack
    layout(w, 96);
    press(w[h]);
  }
  return true;
}

// ---- drawing ---------------------------------------------------------------------------------
static void centered(Canvas& c, Font* f, const char* s, float em, int x, int y, int w, int h, uint32_t col) {
  int tw = Canvas::ttfWidth(f, s, em);
  int cap = (int)Canvas::capHeight(f, em);
  c.ttf(f, x + (w - tw) / 2, y + (h - cap) / 2, s, em, col);
}

static void signalBars(Canvas& c, int x, int y, int rssi, uint32_t col) {
  int lvl = rssi > -55 ? 4 : rssi > -65 ? 3 : rssi > -75 ? 2 : 1;
  for (int i = 0; i < 4; i++) {
    int h = 8 + i * 7;
    c.roundRect(x + i * 11, y + 29 - h, 7, h, 2, col, i < lvl ? 1.f : 0.22f);
  }
}

static void lockIcon(Canvas& c, int x, int y, uint32_t col) {
  c.ring(x + 10, y + 8, 6, 3, col);
  c.roundRect(x, y + 8, 20, 15, 3, col);
}

void SetupUI::draw(Canvas& c) {
  Font* bold = fontBold();
  Font* med = fontMedium();
  c.gradient(BG_TOP, BG_BOT);

  if (screen_ == BUSY) {
    centered(c, med, msg_, 44, 0, 240, c.w, 80, WHITE);
    centered(c, med, "This can take a few seconds", 28, 0, 330, c.w, 40, SOFT);
    return;
  }

  Widget* w = wbuf_;  // shared buffer: a local array would use 5 KB of the 8 KB loop stack
  int n = layout(w, 96);

  if (screen_ == LIST) {
    c.ttf(bold, 40, 30, "Choose a WiFi network", 42, WHITE);
    if (scanning_) c.ttf(med, 700, 38, "Scanning...", 28, SOFT);
    else if (nNets_ == 0) c.ttf(med, 40, 130, "No networks found. Tap Rescan or Other network.", 30, SOFT);
    if (note_[0]) c.ttf(med, 40, 72, note_, 22, SOFT);
  } else {
    c.ttf(med, 190, 34, editingSsid_ ? "Network name" : "Password", 36, WHITE);
    if (!editingSsid_) {
      char t[64];
      snprintf(t, sizeof t, "for %s", ssid);
      c.ttf(med, 190 + Canvas::ttfWidth(med, "Password", 36) + 14, 40, t, 28, SOFT);
    }
    // text field
    int fw = editingSsid_ ? 944 : 800;
    c.roundRect(40, 90, fw, 64, 16, 0x0B0B0B);
    char shown[130];
    if (editingSsid_ || showPw_) snprintf(shown, sizeof shown, "%s", text_);
    else {
      int len = (int)strlen(text_);
      int m = 0;
      for (int i = 0; i < len && m + 4 < (int)sizeof shown; i++) { shown[m++] = (char)0xE2; shown[m++] = (char)0x80; shown[m++] = (char)0xA2; }
      shown[m] = 0;
    }
    const char* p = shown;
    int maxw = fw - 60;
    while (*p && Canvas::ttfWidth(med, p, 36) > maxw) p += ((unsigned char)*p >= 0xE0) ? 3 : 1;
    int tw = c.ttf(med, 64, 90 + (64 - (int)Canvas::capHeight(med, 36)) / 2, p, 36, WHITE);
    c.rect(64 + tw + 3, 104, 3, 36, ACCENT);  // cursor
    if (msg_[0]) c.ttf(med, 44, 166, msg_, 26, msgError_ ? ERR : SOFT);
  }

  for (int i = 0; i < n; i++) {
    const Widget& k = w[i];
    bool down = i == pressed_;
    switch (k.kind) {
      case W_NET: {
        const NetEntry& e = nets_[k.idx];
        c.roundRect(k.x, k.y, k.w, k.h, 16, down ? KEY_DOWN : KEY);
        c.ttf(med, k.x + 26, k.y + (k.h - (int)Canvas::capHeight(med, 32)) / 2, e.ssid, 32, WHITE);
        if (e.secure) lockIcon(c, k.x + k.w - 140, k.y + 19, SOFT);
        signalBars(c, k.x + k.w - 80, k.y + 16, e.rssi, WHITE);
        break;
      }
      case W_RESCAN: case W_OTHER: case W_MORE: case W_CANCEL: case W_BACK: case W_SHOW:
        c.roundRect(k.x, k.y, k.w, k.h, 16, down ? KEY_DOWN : KEY_SPECIAL);
        centered(c, med, k.label, 28, k.x, k.y, k.w, k.h, WHITE);
        break;
      default: {  // keyboard keys
        bool special = k.kind != K_CHAR && k.kind != K_SPACE;
        uint32_t col = down ? KEY_DOWN : (k.kind == K_ENTER ? ACCENT : (special ? KEY_SPECIAL : KEY));
        c.roundRect(k.x, k.y, k.w, k.h, 14, col);
        bool textual = k.kind != K_CHAR;
        centered(c, med, k.label, textual ? 26 : 36, k.x, k.y, k.w, k.h, k.kind == K_ENTER ? 0x121212 : WHITE);
      }
    }
  }
}
