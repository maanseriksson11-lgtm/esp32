#pragma once
// On-screen WiFi setup: network list + touch keyboard. Portable (no Arduino deps) so it can be
// previewed and tested on the host.
#include <stdio.h>
#include "gfx.h"

struct NetEntry {
  char ssid[33];
  int rssi;
  bool secure;
};

class SetupUI {
 public:
  void reset(bool canCancel);  // show the network list
  void setNetworks(const NetEntry* n, int count);
  void setScanning(bool s) { scanning_ = s; }
  void setNote(const char* s) { snprintf(note_, sizeof note_, "%s", s); }  // small grey line under the title
  void showBusy(const char* msg);
  void showError(const char* msg);  // back to the password field with a message

  // Returns true if the screen needs to be redrawn.
  bool onTouch(int x, int y, bool down);
  void draw(Canvas& c);

  // Requests, set by the UI and cleared by the caller.
  bool connectRequested = false, rescanRequested = false, cancelRequested = false, keyboardOpened = false;
  char ssid[33] = "";
  char pass[65] = "";

  bool findChar(char ch, int& x, int& y);  // for tests: centre of a key on the current layer

 private:
  enum Screen { LIST, KEYBOARD, BUSY };
  enum Kind { K_CHAR, K_SHIFT, K_BACKSP, K_SYM, K_SPACE, K_ENTER, W_NET, W_RESCAN, W_OTHER, W_CANCEL, W_MORE, W_SHOW, W_BACK };
  struct Widget { int16_t x, y, w, h; uint8_t kind; char ch; char label[40]; int idx; };

  int layout(Widget* out, int cap);
  int hit(int x, int y);
  void press(const Widget& w);
  void typeChar(char ch);

  Screen screen_ = LIST;
  bool canCancel_ = false, scanning_ = false, showPw_ = false, editingSsid_ = false;
  int layer_ = 0, page_ = 0, pressed_ = -1;
  char text_[65] = "";
  char msg_[96] = "";
  char note_[64] = "";
  bool msgError_ = false;
  NetEntry nets_[32];
  int nNets_ = 0;
  Widget wbuf_[96];
};
