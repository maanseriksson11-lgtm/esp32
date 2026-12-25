#include "gfx.h"
#include <math.h>
#include <string.h>

static inline float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

uint32_t Canvas::mix(uint32_t a, uint32_t b, float t) {
  t = clamp01(t);
  int r = (int)(((a >> 16) & 255) * (1 - t) + ((b >> 16) & 255) * t);
  int g = (int)(((a >> 8) & 255) * (1 - t) + ((b >> 8) & 255) * t);
  int bl = (int)((a & 255) * (1 - t) + (b & 255) * t);
  return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
}

void Canvas::gradient(uint32_t top, uint32_t bottom) {
  for (int y = 0; y < h; y++) {
    uint16_t c = pack(mix(top, bottom, (float)y / (h - 1)));
    uint16_t* row = px + (size_t)y * w;
    for (int x = 0; x < w; x++) row[x] = c;
  }
}

void Canvas::blend(int x, int y, uint32_t rgb, float a) {
  if (x < 0 || y < 0 || x >= w || y >= h || a <= 0.003f) return;
  uint16_t* p = px + (size_t)y * w + x;
  if (a >= 0.997f) { *p = pack(rgb); return; }
  uint16_t d = *p;
  int dr = (d >> 8) & 0xF8, dg = (d >> 3) & 0xFC, db = (d << 3) & 0xF8;
  int r = (int)(dr + (((int)((rgb >> 16) & 255) - dr) * a));
  int g = (int)(dg + (((int)((rgb >> 8) & 255) - dg) * a));
  int b = (int)(db + (((int)(rgb & 255) - db) * a));
  *p = pack(((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b);
}

void Canvas::rect(int x, int y, int rw, int rh, uint32_t rgb, float a) {
  for (int yy = y; yy < y + rh; yy++)
    for (int xx = x; xx < x + rw; xx++) blend(xx, yy, rgb, a);
}

void Canvas::circle(float cx, float cy, float r, uint32_t rgb, float a) {
  int x0 = (int)floorf(cx - r - 1), x1 = (int)ceilf(cx + r + 1);
  int y0 = (int)floorf(cy - r - 1), y1 = (int)ceilf(cy + r + 1);
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
      blend(x, y, rgb, a * clamp01(r - sqrtf(dx * dx + dy * dy) + 0.5f));
    }
}

void Canvas::ring(float cx, float cy, float r, float thick, uint32_t rgb, float a) {
  float ro = r + thick / 2, ri = r - thick / 2;
  int x0 = (int)floorf(cx - ro - 1), x1 = (int)ceilf(cx + ro + 1);
  int y0 = (int)floorf(cy - ro - 1), y1 = (int)ceilf(cy + ro + 1);
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
      float d = sqrtf(dx * dx + dy * dy);
      blend(x, y, rgb, a * clamp01(ro - d + 0.5f) * clamp01(d - ri + 0.5f));
    }
}

void Canvas::capsule(float x0, float y0, float x1, float y1, float r, uint32_t rgb, float a) {
  int bx0 = (int)floorf(fminf(x0, x1) - r - 1), bx1 = (int)ceilf(fmaxf(x0, x1) + r + 1);
  int by0 = (int)floorf(fminf(y0, y1) - r - 1), by1 = (int)ceilf(fmaxf(y0, y1) + r + 1);
  float vx = x1 - x0, vy = y1 - y0;
  float len2 = vx * vx + vy * vy;
  for (int y = by0; y <= by1; y++)
    for (int x = bx0; x <= bx1; x++) {
      float px_ = x + 0.5f - x0, py_ = y + 0.5f - y0;
      float t = len2 > 0 ? clamp01((px_ * vx + py_ * vy) / len2) : 0;
      float dx = px_ - vx * t, dy = py_ - vy * t;
      blend(x, y, rgb, a * clamp01(r - sqrtf(dx * dx + dy * dy) + 0.5f));
    }
}

void Canvas::triangle(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t rgb) {
  int bx0 = (int)floorf(fminf(x0, fminf(x1, x2))), bx1 = (int)ceilf(fmaxf(x0, fmaxf(x1, x2)));
  int by0 = (int)floorf(fminf(y0, fminf(y1, y2))), by1 = (int)ceilf(fmaxf(y0, fmaxf(y1, y2)));
  auto edge = [](float ax, float ay, float bx, float by, float cx, float cy) {
    return (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
  };
  float area = edge(x0, y0, x1, y1, x2, y2);
  if (fabsf(area) < 1e-3f) return;
  float s = area > 0 ? 1.f : -1.f;
  for (int y = by0; y <= by1; y++)
    for (int x = bx0; x <= bx1; x++) {
      float cx = x + 0.5f, cy = y + 0.5f;
      // signed distance-ish to each edge, normalised for a 1px soft border
      float l01 = hypotf(x1 - x0, y1 - y0), l12 = hypotf(x2 - x1, y2 - y1), l20 = hypotf(x0 - x2, y0 - y2);
      float d0 = s * edge(x0, y0, x1, y1, cx, cy) / l01;
      float d1 = s * edge(x1, y1, x2, y2, cx, cy) / l12;
      float d2 = s * edge(x2, y2, x0, y0, cx, cy) / l20;
      blend(x, y, rgb, clamp01(d0 + 0.5f) * clamp01(d1 + 0.5f) * clamp01(d2 + 0.5f));
    }
}

void Canvas::crescent(float cx, float cy, float r, float cdx, float cdy, float cr, uint32_t rgb) {
  int x0 = (int)floorf(cx - r - 1), x1 = (int)ceilf(cx + r + 1);
  int y0 = (int)floorf(cy - r - 1), y1 = (int)ceilf(cy + r + 1);
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
      float inA = clamp01(r - sqrtf(dx * dx + dy * dy) + 0.5f);
      float ex = dx - cdx, ey = dy - cdy;
      float inB = clamp01(cr - sqrtf(ex * ex + ey * ey) + 0.5f);
      blend(x, y, rgb, inA * (1 - inB));
    }
}

// ---- 5x7 font (column-major, bit0 = top row) -------------------------------------------------
struct Glyph { char c; uint8_t col[5]; };
static const Glyph FONT[] = {
  {' ', {0x00, 0x00, 0x00, 0x00, 0x00}}, {'-', {0x08, 0x08, 0x08, 0x08, 0x08}},
  {'.', {0x00, 0x60, 0x60, 0x00, 0x00}}, {',', {0x00, 0x50, 0x30, 0x00, 0x00}},
  {':', {0x00, 0x36, 0x36, 0x00, 0x00}}, {'/', {0x20, 0x10, 0x08, 0x04, 0x02}},
  {'%', {0x23, 0x13, 0x08, 0x64, 0x62}}, {'?', {0x02, 0x01, 0x51, 0x09, 0x06}},
  {'+', {0x08, 0x08, 0x3E, 0x08, 0x08}},
  {'0', {0x3E, 0x51, 0x49, 0x45, 0x3E}}, {'1', {0x00, 0x42, 0x7F, 0x40, 0x00}},
  {'2', {0x42, 0x61, 0x51, 0x49, 0x46}}, {'3', {0x21, 0x41, 0x45, 0x4B, 0x31}},
  {'4', {0x18, 0x14, 0x12, 0x7F, 0x10}}, {'5', {0x27, 0x45, 0x45, 0x45, 0x39}},
  {'6', {0x3C, 0x4A, 0x49, 0x49, 0x30}}, {'7', {0x01, 0x71, 0x09, 0x05, 0x03}},
  {'8', {0x36, 0x49, 0x49, 0x49, 0x36}}, {'9', {0x06, 0x49, 0x49, 0x29, 0x1E}},
  {'A', {0x7E, 0x11, 0x11, 0x11, 0x7E}}, {'B', {0x7F, 0x49, 0x49, 0x49, 0x36}},
  {'C', {0x3E, 0x41, 0x41, 0x41, 0x22}}, {'D', {0x7F, 0x41, 0x41, 0x22, 0x1C}},
  {'E', {0x7F, 0x49, 0x49, 0x49, 0x41}}, {'F', {0x7F, 0x09, 0x09, 0x09, 0x01}},
  {'G', {0x3E, 0x41, 0x49, 0x49, 0x7A}}, {'H', {0x7F, 0x08, 0x08, 0x08, 0x7F}},
  {'I', {0x00, 0x41, 0x7F, 0x41, 0x00}}, {'J', {0x20, 0x40, 0x41, 0x3F, 0x01}},
  {'K', {0x7F, 0x08, 0x14, 0x22, 0x41}}, {'L', {0x7F, 0x40, 0x40, 0x40, 0x40}},
  {'M', {0x7F, 0x02, 0x0C, 0x02, 0x7F}}, {'N', {0x7F, 0x04, 0x08, 0x10, 0x7F}},
  {'O', {0x3E, 0x41, 0x41, 0x41, 0x3E}}, {'P', {0x7F, 0x09, 0x09, 0x09, 0x06}},
  {'Q', {0x3E, 0x41, 0x51, 0x21, 0x5E}}, {'R', {0x7F, 0x09, 0x19, 0x29, 0x46}},
  {'S', {0x46, 0x49, 0x49, 0x49, 0x31}}, {'T', {0x01, 0x01, 0x7F, 0x01, 0x01}},
  {'U', {0x3F, 0x40, 0x40, 0x40, 0x3F}}, {'V', {0x1F, 0x20, 0x40, 0x20, 0x1F}},
  {'W', {0x3F, 0x40, 0x38, 0x40, 0x3F}}, {'X', {0x63, 0x14, 0x08, 0x14, 0x63}},
  {'Y', {0x07, 0x08, 0x70, 0x08, 0x07}}, {'Z', {0x61, 0x51, 0x49, 0x45, 0x43}},
};

static const uint8_t* glyph(char c) {
  if (c >= 'a' && c <= 'z') c -= 32;
  for (const Glyph& g : FONT) if (g.c == c) return g.col;
  return glyph('?');
}

// Accent marks are encoded as bytes 1..3 in the string: 1 = ring (Å), 2 = diaeresis (Ä/Ö/Ü), 3 = acute (É).
// The base letter follows the accent byte.
int Canvas::textWidth(const char* s, int scale) {
  int n = 0;
  for (; *s; s++) if ((uint8_t)*s > 3) n++;
  return n ? n * 6 * scale - scale : 0;
}

int Canvas::text(int x, int y, const char* s, int scale, uint32_t rgb, float a) {
  int x0 = x, accent = 0;
  for (; *s; s++) {
    if ((uint8_t)*s <= 3) { accent = *s; continue; }
    const uint8_t* g = glyph(*s);
    for (int cx = 0; cx < 5; cx++)
      for (int cy = 0; cy < 7; cy++)
        if (g[cx] & (1 << cy)) rect(x + cx * scale, y + cy * scale, scale, scale, rgb, a);
    if (accent == 1) {  // ring
      rect(x + 2 * scale, y - 3 * scale, scale, scale, rgb, a);
      rect(x + 1 * scale, y - 2 * scale, scale, scale, rgb, a);
      rect(x + 3 * scale, y - 2 * scale, scale, scale, rgb, a);
      rect(x + 2 * scale, y - 1 * scale, scale, scale, rgb, a);
    } else if (accent == 2) {
      rect(x + 1 * scale, y - 2 * scale, scale, scale, rgb, a);
      rect(x + 3 * scale, y - 2 * scale, scale, scale, rgb, a);
    } else if (accent == 3) {
      rect(x + 3 * scale, y - 3 * scale, scale, scale, rgb, a);
      rect(x + 2 * scale, y - 2 * scale, scale, scale, rgb, a);
    }
    accent = 0;
    x += 6 * scale;
  }
  return x - x0;
}

// ---- 7-segment digits -------------------------------------------------------------------------
//            a
//          f   b
//            g
//          e   c
//            d
static const uint8_t SEG[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};  // bit0=a .. bit6=g

void Canvas::digit(int x, int y, int dw, int dh, int t, char ch, uint32_t on, uint32_t ghost) {
  uint8_t mask = 0;
  bool ghostAll = true;
  if (ch >= '0' && ch <= '9') mask = SEG[ch - '0'];
  else if (ch == '-') mask = 0x40;
  else if (ch == ' ') ghostAll = false;
  float r = t / 2.f;
  float gap = t * 0.62f;
  float xl = x + r, xr = x + dw - r, yt = y + r, ym = y + dh / 2.f, yb = y + dh - r;
  struct S { float x0, y0, x1, y1; } segs[7] = {
    {xl + gap, yt, xr - gap, yt},   // a
    {xr, yt + gap, xr, ym - gap},   // b
    {xr, ym + gap, xr, yb - gap},   // c
    {xl + gap, yb, xr - gap, yb},   // d
    {xl, ym + gap, xl, yb - gap},   // e
    {xl, yt + gap, xl, ym - gap},   // f
    {xl + gap, ym, xr - gap, ym},   // g
  };
  for (int i = 0; i < 7; i++) {
    bool lit = mask & (1 << i);
    if (!lit && (!ghostAll || ghost == 0)) continue;
    capsule(segs[i].x0, segs[i].y0, segs[i].x1, segs[i].y1, r, lit ? on : ghost);
  }
}
