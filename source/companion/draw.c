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
  orr += (r - orr) * a / 255, og += (g - og) * a / 255, ob += (b - ob) * a / 255;
  *d = 0xFF000000u | orr << 16 | og << 8 | ob;
}

void fb_clear(Color c) {
  uint32_t v = 0xFF000000u | (c >> 8);
  for (int i = 0; i < FW * FH; i++) fb[i] = v;
}

void rect(float x, float y, float w, float h, Color c) { rrect(x, y, w, h, 0, c); }

// coverage of a rounded rectangle, sampled once per pixel with a 1 px soft edge
void rrect(float x, float y, float w, float h, float r, Color c) {
  if (w <= 0 || h <= 0) return;
  if (r > w / 2) r = w / 2;
  if (r > h / 2) r = h / 2;
  int x0 = floorf(x), y0 = floorf(y), x1 = ceilf(x + w), y1 = ceilf(y + h);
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
        if (xx < 0 || xx >= FW) continue;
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
      if (xx < 0 || xx >= FW) continue;
      uint32_t c = px[sy * w + i * w / W];
      if (c & 0xFF) blend(&fb[yy * FW + xx], c, 255);
    }
  }
}
