#include "gfx.h"
#include "fonts.h"
#include <stdlib.h>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"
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
  // RGB565 has only 32/64 levels per channel, which bands on smooth gradients; ordered dithering hides it.
  static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  for (int y = 0; y < h; y++) {
    float t = (float)y / (h - 1);
    float r = ((top >> 16) & 255) * (1 - t) + ((bottom >> 16) & 255) * t;
    float g = ((top >> 8) & 255) * (1 - t) + ((bottom >> 8) & 255) * t;
    float b = (top & 255) * (1 - t) + (bottom & 255) * t;
    uint16_t* row = px + (size_t)y * w;
    for (int x = 0; x < w; x++) {
      float d = (bayer[y & 3][x & 3] + 0.5f) / 16.f;  // 0..1
      int rr = (int)(r + (d - 0.5f) * 8 + 0.5f), gg = (int)(g + (d - 0.5f) * 4 + 0.5f), bb = (int)(b + (d - 0.5f) * 8 + 0.5f);
      rr = rr < 0 ? 0 : (rr > 255 ? 255 : rr); gg = gg < 0 ? 0 : (gg > 255 ? 255 : gg); bb = bb < 0 ? 0 : (bb > 255 ? 255 : bb);
      row[x] = pack(((uint32_t)rr << 16) | ((uint32_t)gg << 8) | (uint32_t)bb);
    }
  }
}

static inline uint32_t packRgb(int r, int g, int b) {
  r = r < 0 ? 0 : (r > 255 ? 255 : r); g = g < 0 ? 0 : (g > 255 ? 255 : g); b = b < 0 ? 0 : (b > 255 ? 255 : b);
  return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

void Canvas::gradientStops(const uint32_t* cols, const float* pos, int n) {
  static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  for (int y = 0; y < h; y++) {
    float t = (float)y / (h - 1);
    int i = 0;
    while (i < n - 2 && t > pos[i + 1]) i++;
    float u = (t - pos[i]) / (pos[i + 1] - pos[i]);
    u = u < 0 ? 0 : (u > 1 ? 1 : u);
    u = u * u * (3 - 2 * u);  // smoothstep between stops
    uint32_t a = cols[i], b = cols[i + 1];
    float r = ((a >> 16) & 255) * (1 - u) + ((b >> 16) & 255) * u;
    float g = ((a >> 8) & 255) * (1 - u) + ((b >> 8) & 255) * u;
    float bl = (a & 255) * (1 - u) + (b & 255) * u;
    uint16_t* row = px + (size_t)y * w;
    for (int x = 0; x < w; x++) {
      float d = (bayer[y & 3][x & 3] + 0.5f) / 16.f - 0.5f;
      row[x] = pack(packRgb((int)(r + d * 8 + 0.5f), (int)(g + d * 4 + 0.5f), (int)(bl + d * 8 + 0.5f)));
    }
  }
}

void Canvas::roundRectStroke(float x, float y, float rw, float rh, float r, float t, uint32_t rgb, float a) {
  float cx = x + rw / 2, cy = y + rh / 2, hx = rw / 2 - r, hy = rh / 2 - r;
  for (int py = (int)floorf(y) - 2; py <= (int)ceilf(y + rh) + 2; py++)
    for (int px_ = (int)floorf(x) - 2; px_ <= (int)ceilf(x + rw) + 2; px_++) {
      float dx = fmaxf(fabsf(px_ + 0.5f - cx) - hx, 0), dy = fmaxf(fabsf(py + 0.5f - cy) - hy, 0);
      float d = sqrtf(dx * dx + dy * dy);  // distance from the inner rect; the edge is at d == r
      blend(px_, py, rgb, a * clamp01(t / 2 + 0.5f - fabsf(d - r)));
    }
}

void Canvas::frost(float x, float y, float rw, float rh, float r, uint32_t tint, float tintA) {
  const int S = 4;  // blur at 1/4 resolution, then upsample
  int x0 = (int)floorf(x), y0 = (int)floorf(y), x1 = (int)ceilf(x + rw), y1 = (int)ceilf(y + rh);
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > w) x1 = w;
  if (y1 > h) y1 = h;
  int sw = (x1 - x0 + S - 1) / S, sh = (y1 - y0 + S - 1) / S;
  if (sw < 2 || sh < 2) return;
  float* a = (float*)malloc(sizeof(float) * 3 * sw * sh);
  float* b = (float*)malloc(sizeof(float) * 3 * sw * sh);
  if (!a || !b) { free(a); free(b); return; }
  for (int j = 0; j < sh; j++)
    for (int i = 0; i < sw; i++) {
      float sr = 0, sg = 0, sb = 0;
      int n = 0;
      for (int jy = 0; jy < S; jy++)
        for (int ix = 0; ix < S; ix++) {
          int xx = x0 + i * S + ix, yy = y0 + j * S + jy;
          if (xx >= x1 || yy >= y1) continue;
          uint16_t p = px[(size_t)yy * w + xx];
          sr += (p >> 8) & 0xF8; sg += (p >> 3) & 0xFC; sb += (p << 3) & 0xF8;
          n++;
        }
      float* o = a + 3 * (j * sw + i);
      o[0] = sr / n; o[1] = sg / n; o[2] = sb / n;
    }
  // two box-blur passes (radius 3) in each direction
  for (int pass = 0; pass < 2; pass++) {
    for (int j = 0; j < sh; j++)
      for (int i = 0; i < sw; i++)
        for (int ch = 0; ch < 3; ch++) {
          float s = 0; int n = 0;
          for (int k = -3; k <= 3; k++) { int ii = i + k; if (ii < 0 || ii >= sw) continue; s += a[3 * (j * sw + ii) + ch]; n++; }
          b[3 * (j * sw + i) + ch] = s / n;
        }
    for (int j = 0; j < sh; j++)
      for (int i = 0; i < sw; i++)
        for (int ch = 0; ch < 3; ch++) {
          float s = 0; int n = 0;
          for (int k = -3; k <= 3; k++) { int jj = j + k; if (jj < 0 || jj >= sh) continue; s += b[3 * (jj * sw + i) + ch]; n++; }
          a[3 * (j * sw + i) + ch] = s / n;
        }
  }
  float cx = x + rw / 2, cy = y + rh / 2, hx = rw / 2 - r, hy = rh / 2 - r;
  float tr = (tint >> 16) & 255, tg = (tint >> 8) & 255, tb = tint & 255;
  for (int py = y0; py < y1; py++) {
    float fy = (py - y0 + 0.5f) / S - 0.5f;
    int j0 = (int)floorf(fy); float wy = fy - j0;
    int j1 = j0 + 1;
    if (j0 < 0) j0 = 0;
    if (j1 > sh - 1) j1 = sh - 1;
    if (j0 > sh - 1) j0 = sh - 1;
    for (int pxl = x0; pxl < x1; pxl++) {
      float dx = fmaxf(fabsf(pxl + 0.5f - cx) - hx, 0), dy = fmaxf(fabsf(py + 0.5f - cy) - hy, 0);
      float cov = clamp01(r - sqrtf(dx * dx + dy * dy) + 0.5f);
      if (cov <= 0.003f) continue;
      float fx = (pxl - x0 + 0.5f) / S - 0.5f;
      int i0 = (int)floorf(fx); float wx = fx - i0;
      int i1 = i0 + 1;
      if (i0 < 0) i0 = 0;
      if (i1 > sw - 1) i1 = sw - 1;
      if (i0 > sw - 1) i0 = sw - 1;
      float col[3];
      for (int ch = 0; ch < 3; ch++) {
        float v00 = a[3 * (j0 * sw + i0) + ch], v10 = a[3 * (j0 * sw + i1) + ch];
        float v01 = a[3 * (j1 * sw + i0) + ch], v11 = a[3 * (j1 * sw + i1) + ch];
        col[ch] = (v00 * (1 - wx) + v10 * wx) * (1 - wy) + (v01 * (1 - wx) + v11 * wx) * wy;
      }
      uint32_t rgb = packRgb((int)(col[0] * (1 - tintA) + tr * tintA), (int)(col[1] * (1 - tintA) + tg * tintA),
                             (int)(col[2] * (1 - tintA) + tb * tintA));
      blend(pxl, py, rgb, cov);
    }
  }
  free(a);
  free(b);
}

int Canvas::dimQ = 256;
int Canvas::textDimQ = 0;
float Canvas::grain = 0;

void Canvas::blend(int x, int y, uint32_t rgb, float a) {
  if (x < clipX0 || y < clipY0 || x >= clipX1 || y >= clipY1 || x < 0 || y < 0 || x >= w || y >= h || a <= 0.003f) return;
  uint16_t* p = px + (size_t)y * w + x;
  rgb = dimRgb(rgb);
  if (a >= 0.997f) { *p = packRaw(rgb); return; }
  uint16_t d = *p;
  int dr = (d >> 8) & 0xF8, dg = (d >> 3) & 0xFC, db = (d << 3) & 0xF8;
  int r = (int)(dr + (((int)((rgb >> 16) & 255) - dr) * a));
  int g = (int)(dg + (((int)((rgb >> 8) & 255) - dg) * a));
  int b = (int)(db + (((int)(rgb & 255) - db) * a));
  *p = packRaw(((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b);
}

void Canvas::desaturate(int x0, int y0, int rw, int rh, float amount, uint32_t tint, float tintAmt) {
  for (int y = y0; y < y0 + rh; y++)
    for (int x = x0; x < x0 + rw; x++) {
      if (x < clipX0 || y < clipY0 || x >= clipX1 || y >= clipY1 || x < 0 || y < 0 || x >= w || y >= h) continue;
      uint16_t* p = px + (size_t)y * w + x;
      uint16_t d = *p;
      float r = (d >> 8) & 0xF8, g = (d >> 3) & 0xFC, b = (d << 3) & 0xF8;
      float lum = 0.3f * r + 0.59f * g + 0.11f * b;
      float tr = (tint >> 16) & 255, tg = (tint >> 8) & 255, tb = tint & 255, tl = (0.3f * tr + 0.59f * tg + 0.11f * tb) + 1.f;
      float k = lum / tl;  // tinted grey keeps the pixel's brightness
      float gr = tr * k * tintAmt + lum * (1 - tintAmt), gg = tg * k * tintAmt + lum * (1 - tintAmt), gb = tb * k * tintAmt + lum * (1 - tintAmt);
      int nr = (int)(r + (gr - r) * amount), ng = (int)(g + (gg - g) * amount), nb = (int)(b + (gb - b) * amount);
      *p = packRaw((uint32_t)(nr < 0 ? 0 : nr > 255 ? 255 : nr) << 16 | (uint32_t)(ng < 0 ? 0 : ng > 255 ? 255 : ng) << 8 | (uint32_t)(nb < 0 ? 0 : nb > 255 ? 255 : nb));
    }
}

void Canvas::snapshot(int x0, int y0, int rw, int rh, uint16_t* out) {
  for (int y = 0; y < rh; y++)
    for (int x = 0; x < rw; x++) {
      int xx = x0 + x, yy = y0 + y;
      out[y * rw + x] = (xx < 0 || yy < 0 || xx >= w || yy >= h) ? 0 : px[(size_t)yy * w + xx];
    }
}

void Canvas::desaturateDiff(int x0, int y0, int rw, int rh, float amount, uint32_t tint, float tintAmt, const uint16_t* before) {
  float tr = (tint >> 16) & 255, tg = (tint >> 8) & 255, tb = tint & 255, tl = (0.3f * tr + 0.59f * tg + 0.11f * tb) + 1.f;
  for (int y = 0; y < rh; y++)
    for (int x = 0; x < rw; x++) {
      int xx = x0 + x, yy = y0 + y;
      if (xx < clipX0 || yy < clipY0 || xx >= clipX1 || yy >= clipY1 || xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
      uint16_t* p = px + (size_t)yy * w + xx;
      uint16_t d = *p, b = before[y * rw + x];
      if (d == b) continue;
      float r = (d >> 8) & 0xF8, g = (d >> 3) & 0xFC, bl = (d << 3) & 0xF8;
      float br = (b >> 8) & 0xF8, bg = (b >> 3) & 0xFC, bb = (b << 3) & 0xF8;
      float diff = fmaxf(fabsf(r - br), fmaxf(fabsf(g - bg), fabsf(bl - bb)));
      float wgt = fminf(diff / 40.f, 1.f) * amount;  // edge pixels blend, untouched background stays untouched
      float lum = 0.3f * r + 0.59f * g + 0.11f * bl, k = lum / tl;
      float gr = tr * k * tintAmt + lum * (1 - tintAmt), gg = tg * k * tintAmt + lum * (1 - tintAmt), gb = tb * k * tintAmt + lum * (1 - tintAmt);
      int nr = (int)(r + (gr - r) * wgt), ng = (int)(g + (gg - g) * wgt), nb = (int)(bl + (gb - bl) * wgt);
      *p = packRaw((uint32_t)(nr < 0 ? 0 : nr > 255 ? 255 : nr) << 16 | (uint32_t)(ng < 0 ? 0 : ng > 255 ? 255 : ng) << 8 | (uint32_t)(nb < 0 ? 0 : nb > 255 ? 255 : nb));
    }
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

void Canvas::glow(float x, float y, float rw, float rh, float r, float spread, uint32_t rgb, float strength) {
  float cx = x + rw / 2, cy = y + rh / 2, hx = rw / 2 - r, hy = rh / 2 - r;
  int x0 = (int)floorf(x - spread) - 1, x1 = (int)ceilf(x + rw + spread) + 1;
  int y0 = (int)floorf(y - spread) - 1, y1 = (int)ceilf(y + rh + spread) + 1;
  int ix0 = (int)ceilf(x + r), ix1 = (int)floorf(x + rw - r);  // columns that are fully inside on straight rows
  for (int py = y0; py <= y1; py++) {
    bool straightRow = py >= (int)ceilf(y + r) && py <= (int)floorf(y + rh - r);
    for (int px_ = x0; px_ <= x1; px_++) {
      if (straightRow && px_ >= ix0 && px_ < ix1) { px_ = ix1 - 1; continue; }  // skip the interior
      float dx = fmaxf(fabsf(px_ + 0.5f - cx) - hx, 0), dy = fmaxf(fabsf(py + 0.5f - cy) - hy, 0);
      float d = sqrtf(dx * dx + dy * dy) - r;  // distance outside the edge
      if (d <= -1 || d >= spread) continue;
      float t = 1.f - (d < 0 ? 0.f : d) / spread;
      blend(px_, py, rgb, strength * t * t * t);
    }
  }
}

void Canvas::roundRectV(float x, float y, float rw, float rh, float r, uint32_t top, uint32_t bottom) {
  static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  float cx = x + rw / 2, cy = y + rh / 2, hx = rw / 2 - r, hy = rh / 2 - r;
  for (int py = (int)floorf(y) - 1; py <= (int)ceilf(y + rh) + 1; py++) {
    float t = clamp01((py + 0.5f - y) / rh);
    float fr = ((top >> 16) & 255) * (1 - t) + ((bottom >> 16) & 255) * t;
    float fg = ((top >> 8) & 255) * (1 - t) + ((bottom >> 8) & 255) * t;
    float fb = (top & 255) * (1 - t) + (bottom & 255) * t;
    for (int px_ = (int)floorf(x) - 1; px_ <= (int)ceilf(x + rw) + 1; px_++) {
      float dx = fmaxf(fabsf(px_ + 0.5f - cx) - hx, 0), dy = fmaxf(fabsf(py + 0.5f - cy) - hy, 0);
      float cov = clamp01(r - sqrtf(dx * dx + dy * dy) + 0.5f);
      if (cov <= 0.003f) continue;
      float d = (bayer[py & 3][px_ & 3] + 0.5f) / 16.f - 0.5f;  // dither hides banding on RGB565
      if (grain > 0) { uint32_t hsh = (uint32_t)px_ * 73856093u ^ (uint32_t)py * 19349663u; hsh ^= hsh >> 13; hsh *= 0x5bd1e995u; hsh ^= hsh >> 15; d += ((hsh & 255) / 255.f - 0.5f) * grain; }
      blend(px_, py, packRgb((int)(fr + d * 8 + 0.5f), (int)(fg + d * 4 + 0.5f), (int)(fb + d * 8 + 0.5f)), cov);
    }
  }
}

void Canvas::roundRect(float x, float y, float rw, float rh, float r, uint32_t rgb, float a) {
  float cx = x + rw / 2, cy = y + rh / 2, hx = rw / 2 - r, hy = rh / 2 - r;
  for (int py = (int)floorf(y) - 1; py <= (int)ceilf(y + rh) + 1; py++)
    for (int px_ = (int)floorf(x) - 1; px_ <= (int)ceilf(x + rw) + 1; px_++) {
      float dx = fmaxf(fabsf(px_ + 0.5f - cx) - hx, 0), dy = fmaxf(fabsf(py + 0.5f - cy) - hy, 0);
      blend(px_, py, rgb, a * clamp01(r - sqrtf(dx * dx + dy * dy) + 0.5f));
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

// ---- TrueType text (stb_truetype) ---------------------------------------------------------------
struct Font { stbtt_fontinfo info; };
static Font F_BOLD, F_MED, F_HAND, F_HEAVY;
static bool fontsReady = false;

static void initFonts() {
  if (fontsReady) return;
  stbtt_InitFont(&F_BOLD.info, font_bold, 0);
  stbtt_InitFont(&F_MED.info, font_medium, 0);
  stbtt_InitFont(&F_HAND.info, font_hand, 0);
  stbtt_InitFont(&F_HEAVY.info, font_heavy, 0);
  fontsReady = true;
}
Font* fontBold() { initFonts(); return &F_BOLD; }
Font* fontMedium() { initFonts(); return &F_MED; }
Font* fontHand() { initFonts(); return &F_HAND; }
Font* fontHeavy() { initFonts(); return &F_HEAVY; }

// Small glyph-bitmap cache: the same big digits are redrawn every second.
struct CacheEntry { const Font* f; int cp; float em; unsigned char* bmp; bool used; int w, h, ox, oy; };
static CacheEntry cache[160];  // the on-screen keyboard alone needs ~60 different glyphs
static int cacheNext = 0;

static const CacheEntry* getGlyph(const Font* f, int cp, float em) {
  for (auto& e : cache) if (e.used && e.f == f && e.cp == cp && e.em == em) return &e;
  CacheEntry& e = cache[cacheNext];
  cacheNext = (cacheNext + 1) % (int)(sizeof cache / sizeof cache[0]);
  if (e.bmp) stbtt_FreeBitmap(e.bmp, nullptr);
  e.bmp = nullptr;
  float sc = stbtt_ScaleForMappingEmToPixels(&f->info, em);
  e.bmp = stbtt_GetCodepointBitmap(&f->info, sc, sc, cp, &e.w, &e.h, &e.ox, &e.oy);
  e.f = f; e.cp = cp; e.em = em; e.used = true;
  if (!e.bmp) e.w = e.h = 0;  // e.g. space
  return &e;
}

static int nextCp(const char*& s) {
  const unsigned char* p = (const unsigned char*)s;
  int c = *p++;
  if (c >= 0xF0) { c = ((c & 7) << 18) | ((p[0] & 63) << 12) | ((p[1] & 63) << 6) | (p[2] & 63); p += 3; }
  else if (c >= 0xE0) { c = ((c & 15) << 12) | ((p[0] & 63) << 6) | (p[1] & 63); p += 2; }
  else if (c >= 0xC0) { c = ((c & 31) << 6) | (p[0] & 63); p += 1; }
  s = (const char*)p;
  return c;
}

float Canvas::advance(Font* f, int cp, float em) {
  int adv, lsb;
  stbtt_GetCodepointHMetrics(&f->info, cp, &adv, &lsb);
  return adv * stbtt_ScaleForMappingEmToPixels(&f->info, em);
}

void Canvas::inkBounds(Font* f, int cp, float em, float* left, float* right) {
  float sc = stbtt_ScaleForMappingEmToPixels(&f->info, em);
  int x0, y0, x1, y1;
  stbtt_GetCodepointBitmapBox(&f->info, cp, sc, sc, &x0, &y0, &x1, &y1);
  *left = (float)x0;
  *right = (float)x1;
}

float Canvas::capHeight(Font* f, float em) {
  int x0, y0, x1, y1;
  stbtt_GetCodepointBox(&f->info, 'H', &x0, &y0, &x1, &y1);
  return y1 * stbtt_ScaleForMappingEmToPixels(&f->info, em);
}

int Canvas::ttfWidth(Font* f, const char* s, float em, float track) {
  float w = 0;
  int n = 0;
  while (*s) { w += advance(f, nextCp(s), em) + track * em; n++; }
  return (int)(n ? w - track * em : 0);
}

// y = top of capital letters; text is positioned on the baseline below that.
int Canvas::ttf(Font* f, int x, int y, const char* s, float em, uint32_t rgb, float a, float track) {
  struct DimScope {  // small text may stay brighter than the rest at night
    int saved; DimScope(float e) : saved(dimQ) { if (e <= 30.f && textDimQ > dimQ) dimQ = textDimQ; } ~DimScope() { dimQ = saved; }
  } dimScope(em);
  float base = y + capHeight(f, em);
  float pen = x;
  while (*s) {
    int cp = nextCp(s);
    const CacheEntry* g = getGlyph(f, cp, em);
    int gx = (int)lroundf(pen) + g->ox, gy = (int)lroundf(base) + g->oy;
    for (int j = 0; j < g->h; j++)
      for (int i = 0; i < g->w; i++) {
        unsigned char cov = g->bmp[j * g->w + i];
        if (cov) blend(gx + i, gy + j, rgb, a * cov / 255.f);
      }
    pen += advance(f, cp, em) + track * em;
  }
  return (int)(pen - x);
}
