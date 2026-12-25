#pragma once
// Tiny anti-aliased software renderer on an RGB565 framebuffer.
// Portable (no Arduino deps) so the same code runs on the ESP32 and in the host preview.
#include <stdint.h>

struct Font;

struct Canvas {
  uint16_t* px;
  int w, h;
  int clipX0 = 0, clipY0 = 0, clipX1 = 1 << 20, clipY1 = 1 << 20;  // draw only inside [x0,x1) x [y0,y1)
  void setClip(int x0, int y0, int x1, int y1) { clipX0 = x0; clipY0 = y0; clipX1 = x1; clipY1 = y1; }
  void clearClip() { clipX0 = clipY0 = 0; clipX1 = clipY1 = 1 << 20; }

  // Global brightness 0..256 applied to every colour written (night dimming; the backlight is only on/off).
  static int dimQ;
  static int textDimQ;  // if larger than dimQ, small text (em <= 30) is drawn with this brightness instead (0 = off)
  static float grain;  // film-grain amount used by roundRectV (0 = off)
  static uint32_t dimRgb(uint32_t rgb) {
    if (dimQ >= 256) return rgb;
    return ((((rgb >> 16) & 255) * dimQ >> 8) << 16) | ((((rgb >> 8) & 255) * dimQ >> 8) << 8) | ((rgb & 255) * dimQ >> 8);
  }
  static uint16_t packRaw(uint32_t rgb) {
    return (uint16_t)(((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
  }
  static uint16_t pack(uint32_t rgb) { return packRaw(dimRgb(rgb)); }
  static uint32_t mix(uint32_t a, uint32_t b, float t);  // 0xRRGGBB lerp

  void gradient(uint32_t top, uint32_t bottom);
  // Vertical multi-stop gradient (pos 0..1 from top), dithered.
  void gradientStops(const uint32_t* cols, const float* pos, int n);
  // Outline of a rounded rect (centred on the edge), thickness t.
  void roundRectStroke(float x, float y, float w, float h, float r, float t, uint32_t rgb, float a = 1.f);
  // Frosted glass: blur what is already in the rounded rect, then tint it.
  void frost(float x, float y, float w, float h, float r, uint32_t tint, float tintA);
  void blend(int x, int y, uint32_t rgb, float a);
  // Pull the colours inside a rect towards grey (amount 0..1), tinted by `tint` at tintAmt.
  void desaturate(int x, int y, int w, int h, float amount, uint32_t tint, float tintAmt);
  // Copy a region, and later desaturate only the pixels that changed since (e.g. an icon drawn over a tile).
  void snapshot(int x, int y, int w, int h, uint16_t* out);
  void desaturateDiff(int x, int y, int w, int h, float amount, uint32_t tint, float tintAmt, const uint16_t* before);
  void rect(int x, int y, int w, int h, uint32_t rgb, float a = 1.f);
  void circle(float cx, float cy, float r, uint32_t rgb, float a = 1.f);
  // Soft glow just outside a rounded rect (nothing is drawn inside it): quadratic falloff over `spread` px.
  void glow(float x, float y, float w, float h, float r, float spread, uint32_t rgb, float strength);
  // Rounded rect with a vertical colour gradient (top -> bottom).
  void roundRectV(float x, float y, float w, float h, float r, uint32_t top, uint32_t bottom);
  void roundRect(float x, float y, float w, float h, float r, uint32_t rgb, float a = 1.f);
  void ring(float cx, float cy, float r, float thick, uint32_t rgb, float a = 1.f);
  void capsule(float x0, float y0, float x1, float y1, float r, uint32_t rgb, float a = 1.f);
  void triangle(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t rgb);
  // circle A minus circle B (crescent moon)
  void crescent(float cx, float cy, float r, float cutDx, float cutDy, float cutR, uint32_t rgb);

  // TrueType text. y = top of capital letters, em = font size in px, track = extra spacing (in em).
  int ttf(Font* f, int x, int y, const char* utf8, float em, uint32_t rgb, float a = 1.f, float track = 0);
  static int ttfWidth(Font* f, const char* utf8, float em, float track = 0);
  static float advance(Font* f, int codepoint, float em);
  static float capHeight(Font* f, float em);
  // Horizontal ink extent of a glyph relative to its pen origin (where ttf() would start drawing it).
  static void inkBounds(Font* f, int codepoint, float em, float* left, float* right);
};

Font* fontBold();    // Poppins SemiBold
Font* fontMedium();  // Poppins Medium
Font* fontHand();    // Instrument Serif Italic (greeting)
Font* fontHeavy();   // Poppins ExtraBold, digits and punctuation only
