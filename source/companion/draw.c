// Small software renderer for the companion screen: rounded rectangles with smooth edges, text, icons.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#include "draw.h"

uint32_t *fb;
int FW, FH;
float S = 1;
static int cx0_, cy0_, cx1_ = 1 << 30, cy1_ = 1 << 30; // clip rectangle in pixels
void clip(float x, float y, float w, float h) { cx0_ = floorf(x), cy0_ = floorf(y), cx1_ = ceilf(x + w), cy1_ = ceilf(y + h); }
void clip_reset(void) { cx0_ = cy0_ = 0, cx1_ = cy1_ = 1 << 30; }
#define INSIDE(xx, yy) ((xx) >= cx0_ && (xx) < cx1_ && (yy) >= cy0_ && (yy) < cy1_)

void fb_init(int w, int h) {
  free(fb);
  FW = w, FH = h;
  fb = calloc(w * h, 4);
  S = w / 640.f < h / 480.f ? w / 640.f : h / 480.f;
}

static inline void blend(uint32_t *d, Color c, int cov) { // cov 0..255
  int a = (c & 0xFF) * cov / 255;
  if (a <= 0) return;
  uint32_t o = *d;
  int r = c >> 24, g = c >> 16 & 255, b = c >> 8 & 255;
  int orr = o >> 16 & 255, og = o >> 8 & 255, ob = o & 255;
  int oa = o >> 24; // the frame may be see-through (overlays): colours are kept premultiplied, as Wayland expects
  orr += (r - orr) * a / 255, og += (g - og) * a / 255, ob += (b - ob) * a / 255, oa += (255 - oa) * a / 255;
  *d = (uint32_t)oa << 24 | orr << 16 | og << 8 | ob;
}

void fb_clear(Color c) { // alpha below 255 gives a see-through frame
  int a = c & 255, r = (c >> 24) * a / 255, g = (c >> 16 & 255) * a / 255, b = (c >> 8 & 255) * a / 255;
  uint32_t v = (uint32_t)a << 24 | r << 16 | g << 8 | b;
  for (int i = 0; i < FW * FH; i++) fb[i] = v;
}

void rect(float x, float y, float w, float h, Color c) { rrect(x, y, w, h, 0, c); }

// coverage of a rounded rectangle, sampled once per pixel with a 1 px soft edge
void rrect(float x, float y, float w, float h, float r, Color c) {
  if (w <= 0 || h <= 0) return;
  if (r > w / 2) r = w / 2;
  if (r > h / 2) r = h / 2;
  int x0 = floorf(x), y0 = floorf(y), x1 = ceilf(x + w), y1 = ceilf(y + h);
  if (x0 < cx0_) x0 = cx0_;
  if (y0 < cy0_) y0 = cy0_;
  if (x1 > cx1_) x1 = cx1_;
  if (y1 > cy1_) y1 = cy1_;
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > FW) x1 = FW;
  if (y1 > FH) y1 = FH;
  float cx0 = x + r, cy0 = y + r, cx1 = x + w - r, cy1 = y + h - r;
  for (int py = y0; py < y1; py++) {
    float fy = py + .5f;
    float vy = fminf(fy - y, y + h - fy) + .5f;
    if (vy <= 0) continue;
    for (int px = x0; px < x1; px++) {
      float fx = px + .5f, cov;
      float dx = fx < cx0 ? cx0 - fx : fx > cx1 ? fx - cx1 : 0, dy = fy < cy0 ? cy0 - fy : fy > cy1 ? fy - cy1 : 0;
      if (dx > 0 && dy > 0 && r > 0)
        cov = r - sqrtf(dx * dx + dy * dy) + .5f;
      else {
        float vx = fminf(fx - x, x + w - fx) + .5f;
        cov = fminf(vx, vy);
      }
      if (cov <= 0) continue;
      blend(&fb[py * FW + px], c, cov >= 1 ? 255 : (int)(cov * 255));
    }
  }
}

void card(float x, float y, float w, float h, float r, Color fill, Color line) {
  rrect(x, y + 2 * S, w, h, r, 0x00000022);
  rrect(x, y, w, h, r, line);
  rrect(x + S, y + S, w - 2 * S, h - 2 * S, r - S, fill);
}

// ---- text
static stbtt_fontinfo font_[2];
static unsigned char *font_data_[2];
bool fonts_load(const char *medium, const char *bold) {
  const char *p[2] = {medium, bold};
  for (int i = 0; i < 2; i++) {
    FILE *f = fopen(p[i], "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    font_data_[i] = malloc(n);
    if (fread(font_data_[i], 1, n, f) != (size_t)n) {
      fclose(f);
      return false;
    }
    fclose(f);
    if (!stbtt_InitFont(&font_[i], font_data_[i], 0)) return false;
  }
  return true;
}

typedef struct {
  int cp, px, bold;
  int w, h, xo, yo, adv;
  unsigned char *bmp;
} Glyph;
#define CACHE 2048
static Glyph cache_[CACHE];

static uint32_t next_cp(const char **s) {
  const unsigned char *p = (const unsigned char *)*s;
  uint32_t c = *p++;
  if (c >= 0xF0) c = (c & 7) << 18 | (p[0] & 63) << 12 | (p[1] & 63) << 6 | (p[2] & 63), p += 3;
  else if (c >= 0xE0) c = (c & 15) << 12 | (p[0] & 63) << 6 | (p[1] & 63), p += 2;
  else if (c >= 0xC0) c = (c & 31) << 6 | (p[0] & 63), p += 1;
  *s = (const char *)p;
  return c;
}

static Glyph *glyph(int cp, int px, int bold) {
  unsigned h = (cp * 31 + px * 7 + bold) % CACHE;
  for (int i = 0; i < 8; i++) {
    Glyph *g = &cache_[(h + i) % CACHE];
    if (g->bmp && g->cp == cp && g->px == px && g->bold == bold) return g;
    if (!g->bmp || i == 7) {
      if (g->bmp) free(g->bmp);
      stbtt_fontinfo *f = &font_[bold];
      float sc = stbtt_ScaleForPixelHeight(f, px);
      int adv, lsb;
      stbtt_GetCodepointHMetrics(f, cp, &adv, &lsb);
      g->cp = cp, g->px = px, g->bold = bold;
      g->adv = lroundf(adv * sc);
      g->bmp = stbtt_GetCodepointBitmap(f, sc, sc, cp, &g->w, &g->h, &g->xo, &g->yo);
      if (!g->bmp) g->bmp = calloc(1, 1), g->w = g->h = 0;
      return g;
    }
  }
  return NULL;
}

static int ascent(int px, int bold) {
  int a, d, l;
  stbtt_GetFontVMetrics(&font_[bold], &a, &d, &l);
  return lroundf(a * stbtt_ScaleForPixelHeight(&font_[bold], px));
}

float text_w(float size, bool bold, const char *s) {
  int px = lroundf(size * S), w = 0;
  while (*s) w += glyph(next_cp(&s), px, bold)->adv;
  return w;
}

// y is the top of the line box; align: 0 left, 1 centre, 2 right. Returns the width drawn.
float text(float x, float y, float size, bool bold, Color c, const char *s, int align) {
  int px = lroundf(size * S);
  float w = text_w(size, bold, s);
  if (align == 1) x -= w / 2;
  if (align == 2) x -= w;
  int bx = lroundf(x), base = lroundf(y) + ascent(px, bold);
  while (*s) {
    Glyph *g = glyph(next_cp(&s), px, bold);
    for (int j = 0; j < g->h; j++) {
      int yy = base + g->yo + j;
      if (yy < 0 || yy >= FH) continue;
      for (int i = 0; i < g->w; i++) {
        int xx = bx + g->xo + i;
        if (xx < 0 || xx >= FW || !INSIDE(xx, yy)) continue;
        int v = g->bmp[j * g->w + i];
        if (v) blend(&fb[yy * FW + xx], c, v);
      }
    }
    bx += g->adv;
  }
  return w;
}

// draws s shortened with "…" so it fits in maxw
float text_fit(float x, float y, float size, bool bold, Color c, const char *s, float maxw, int align) {
  if (text_w(size, bold, s) <= maxw) return text(x, y, size, bold, c, s, align);
  char b[256];
  int n = snprintf(b, sizeof b - 4, "%s", s);
  while (n > 0) {
    do n--;
    while (n > 0 && ((unsigned char)b[n] & 0xC0) == 0x80);
    strcpy(b + n, "…");
    if (text_w(size, bold, b) <= maxw) break;
  }
  return text(x, y, size, bold, c, b, align);
}

// RGBA (0xRRGGBBAA) image, scaled with nearest neighbour; alpha 0 pixels are skipped
void image(const uint32_t *px, int w, int h, float x, float y, float dw, float dh) {
  int x0 = lroundf(x), y0 = lroundf(y), W = lroundf(dw), H = lroundf(dh);
  for (int j = 0; j < H; j++) {
    int yy = y0 + j;
    if (yy < 0 || yy >= FH) continue;
    int sy = j * h / H;
    for (int i = 0; i < W; i++) {
      int xx = x0 + i;
      if (xx < 0 || xx >= FW || !INSIDE(xx, yy)) continue;
      uint32_t c = px[sy * w + i * w / W];
      if (c & 0xFF) blend(&fb[yy * FW + xx], c, 255);
    }
  }
}

// Pixel art at a non-integer scale: sharp bilinear (whole source pixels stay crisp, only their edges are blended).
// The source is opaque 0xRRGGBBAA.
void image_sharp(const uint32_t *px, int w, int h, float x, float y, float dw, float dh) {
  int x0 = lroundf(x), y0 = lroundf(y), W = lroundf(dw), H = lroundf(dh);
  static int cw, ch, cW, cH, *ix, *iy;
  static uint8_t *fx, *fy;
  if (cw != w || ch != h || cW != W || cH != H) { // per-column and per-row source pair and weight, kept between frames
    free(ix), free(iy), free(fx), free(fy);
    ix = malloc(W * sizeof *ix), iy = malloc(H * sizeof *iy), fx = malloc(W), fy = malloc(H);
    for (int pass = 0; pass < 2; pass++) {
      int n = pass ? H : W, src = pass ? h : w, *idx = pass ? iy : ix;
      uint8_t *f = pass ? fy : fx;
      float scale = (float)n / src;
      for (int i = 0; i < n; i++) { // the output pixel covers [t0, t1) of the source: area weights of the (at most) two texels
        float t0 = i / scale, t1 = (i + 1) / scale;
        int a = (int)t0, b = (int)(t1 - 1e-4f);
        float wgt = b > a ? (t1 - b) / (t1 - t0) : 0;
        if (a >= src - 1) a = src - 1, wgt = 0;
        idx[i] = a, f[i] = (uint8_t)(wgt < 0 ? 0 : wgt > 1 ? 255 : wgt * 255 + .5f);
      }
    }
    cw = w, ch = h, cW = W, cH = H;
  }
  for (int j = 0; j < H; j++) {
    int yy = y0 + j;
    if (yy < 0 || yy >= FH) continue;
    const uint32_t *r0 = px + iy[j] * w, *r1 = iy[j] + 1 < h ? r0 + w : r0;
    int b = fy[j], a = 255 - b;
    for (int i = 0; i < W; i++) {
      int xx = x0 + i;
      if (xx < 0 || xx >= FW) continue;
      int k = ix[i], k1 = k + 1 < w ? k + 1 : k, d = fx[i], c = 255 - d;
      uint32_t p00 = r0[k], p01 = r0[k1], p10 = r1[k], p11 = r1[k1], o = 0xFF000000;
      for (int s = 8; s < 32; s += 8) {
        int v0 = ((p00 >> s & 255) * c + (p01 >> s & 255) * d), v1 = ((p10 >> s & 255) * c + (p11 >> s & 255) * d);
        o |= (uint32_t)((v0 * a + v1 * b + 32512) / 65025) << (s - 8);
      }
      fb[yy * FW + xx] = o;
    }
  }
}

// filled triangle with a soft 1 px edge (icons)
void tri(float ax, float ay, float bx, float by, float cx, float cy, Color c) {
  float area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
  if (fabsf(area) < 1e-3f) return;
  if (area < 0) { float t = bx; bx = cx, cx = t; t = by; by = cy, cy = t; }
  float px_[3] = {ax, bx, cx}, py_[3] = {ay, by, cy}, nx[3], ny[3], d0[3];
  for (int e = 0; e < 3; e++) { // inward normals, unit length
    int f = (e + 1) % 3;
    float ex = px_[f] - px_[e], ey = py_[f] - py_[e], l = sqrtf(ex * ex + ey * ey);
    nx[e] = -ey / l, ny[e] = ex / l, d0[e] = nx[e] * px_[e] + ny[e] * py_[e];
  }
  int x0 = floorf(fminf(ax, fminf(bx, cx))), x1 = ceilf(fmaxf(ax, fmaxf(bx, cx))), y0 = floorf(fminf(ay, fminf(by, cy))), y1 = ceilf(fmaxf(ay, fmaxf(by, cy)));
  for (int y = y0 < 0 ? 0 : y0; y < y1 && y < FH; y++)
    for (int x = x0 < 0 ? 0 : x0; x < x1 && x < FW; x++) {
      if (!INSIDE(x, y)) continue;
      float m = 1e9f;
      for (int e = 0; e < 3; e++) m = fminf(m, nx[e] * (x + .5f) + ny[e] * (y + .5f) - d0[e]);
      float cov = m + .5f;
      if (cov > 0) blend(&fb[y * FW + x], c, cov >= 1 ? 255 : (int)(cov * 255));
    }
}

// a picture (0xRRGGBBAA) scaled smoothly into a rounded rectangle; uv crops the source (0..1)
void image_smooth(const uint32_t *px, int w, int h, float x, float y, float dw, float dh, float radius) {
  int x0 = floorf(x), y0 = floorf(y), x1 = ceilf(x + dw), y1 = ceilf(y + dh);
  float sx = (float)w / dw, sy = (float)h / dh;
  for (int yy = y0 < 0 ? 0 : y0; yy < y1 && yy < FH; yy++)
    for (int xx = x0 < 0 ? 0 : x0; xx < x1 && xx < FW; xx++) {
      if (!INSIDE(xx, yy)) continue;
      float fx = xx + .5f, fy = yy + .5f, cov = 1;
      if (radius > 0) { // rounded corners
        float ddx = fx < x + radius ? x + radius - fx : fx > x + dw - radius ? fx - (x + dw - radius) : 0;
        float ddy = fy < y + radius ? y + radius - fy : fy > y + dh - radius ? fy - (y + dh - radius) : 0;
        if (ddx > 0 && ddy > 0) cov = radius - sqrtf(ddx * ddx + ddy * ddy) + .5f;
      }
      if (cov <= 0) continue;
      // box filter when shrinking a lot, bilinear otherwise
      float u = (fx - x) * sx - .5f, v = (fy - y) * sy - .5f;
      int n = sx > 2 ? (int)sx : 1, m = sy > 2 ? (int)sy : 1;
      unsigned r = 0, g = 0, b = 0, a = 0, k = 0;
      for (int j = 0; j < m; j++)
        for (int i = 0; i < n; i++) {
          float uu = u + (i - (n - 1) / 2.f), vv = v + (j - (m - 1) / 2.f);
          int iu = (int)floorf(uu), iv = (int)floorf(vv);
          float tu = uu - iu, tv = vv - iv;
          for (int q = 0; q < 4; q++) {
            int qx = iu + (q & 1), qy = iv + (q >> 1);
            qx = qx < 0 ? 0 : qx >= w ? w - 1 : qx, qy = qy < 0 ? 0 : qy >= h ? h - 1 : qy;
            float wt = ((q & 1) ? tu : 1 - tu) * ((q >> 1) ? tv : 1 - tv);
            uint32_t c = px[qy * w + qx];
            unsigned wi = (unsigned)(wt * 256);
            r += (c >> 24) * wi, g += (c >> 16 & 255) * wi, b += (c >> 8 & 255) * wi, a += (c & 255) * wi, k += wi;
          }
        }
      if (!k) continue;
      Color c = (r / k) << 24 | (g / k) << 16 | (b / k) << 8 | 255;
      int al = (int)(a / k * (cov >= 1 ? 1 : cov));
      blend(&fb[yy * FW + xx], c, al > 255 ? 255 : al);
    }
}

// a thick line with round ends (icons)
void line(float ax, float ay, float bx, float by, float wdt, Color c) {
  float r = wdt / 2, dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
  int x0 = floorf(fminf(ax, bx) - r - 1), x1 = ceilf(fmaxf(ax, bx) + r + 1), y0 = floorf(fminf(ay, by) - r - 1), y1 = ceilf(fmaxf(ay, by) + r + 1);
  for (int y = y0 < 0 ? 0 : y0; y < y1 && y < FH; y++)
    for (int x = x0 < 0 ? 0 : x0; x < x1 && x < FW; x++) {
      if (!INSIDE(x, y)) continue;
      float px = x + .5f - ax, py = y + .5f - ay, t = l2 > 0 ? (px * dx + py * dy) / l2 : 0;
      t = t < 0 ? 0 : t > 1 ? 1 : t;
      float ex = px - t * dx, ey = py - t * dy, cov = r - sqrtf(ex * ex + ey * ey) + .5f;
      if (cov > 0) blend(&fb[y * FW + x], c, cov >= 1 ? 255 : (int)(cov * 255));
    }
}
