#pragma once
// Tiny anti-aliased software renderer on an RGB565 framebuffer.
// Portable (no Arduino deps) so the same code runs on the ESP32 and in the host preview.
#include <stdint.h>

struct Font;

struct Canvas {
  uint16_t* px;
  int w, h;

  static uint16_t pack(uint32_t rgb) {
    return (uint16_t)(((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
  }
  static uint32_t mix(uint32_t a, uint32_t b, float t);  // 0xRRGGBB lerp

  void gradient(uint32_t top, uint32_t bottom);
  void blend(int x, int y, uint32_t rgb, float a);
  void rect(int x, int y, int w, int h, uint32_t rgb, float a = 1.f);
  void circle(float cx, float cy, float r, uint32_t rgb, float a = 1.f);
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
};

Font* fontBold();    // Poppins Light
Font* fontMedium();  // Poppins Medium
