// frieNDS companion: tiny GBA-style renderer. See gba.h.
#include "gba.h"
#include <stdlib.h>
#include <string.h>
#include "emerald.h"

bool rom_copy(uint32_t addr, void *out, int n) {
  uint8_t *o = out;
  while (n > 0) {
    int k = n > 2048 ? 2048 : n;
    const uint8_t *p = rom(addr, k);
    if (!p) return false;
    memcpy(o, p, k);
    o += k, addr += k, n -= k;
  }
  return true;
}

// GBA BIOS LZ77 (type 0x10), read straight from the ROM page cache
uint8_t *lz77_rom(uint32_t addr, int *size) {
  uint8_t h[4];
  if (!rom_copy(addr, h, 4) || h[0] != 0x10) return NULL;
  int n = h[1] | h[2] << 8 | h[3] << 16;
  if (n <= 0 || n > 0x40000) return NULL;
  uint8_t *o = malloc(n);
  int k = 0;
  uint32_t a = addr + 4;
  while (k < n) {
    const uint8_t *f = rom(a++, 1);
    if (!f) goto fail;
    uint8_t flags = *f;
    for (int b = 0; b < 8 && k < n; b++) {
      if (flags & (0x80 >> b)) {
        const uint8_t *p = rom(a, 2);
        if (!p) goto fail;
        a += 2;
        int len = (p[0] >> 4) + 3, disp = ((p[0] & 15) << 8 | p[1]) + 1;
        if (disp > k) goto fail;
        for (int i = 0; i < len && k < n; i++, k++) o[k] = o[k - disp];
      } else {
        const uint8_t *p = rom(a++, 1);
        if (!p) goto fail;
        o[k++] = *p;
      }
    }
  }
  if (size) *size = n;
  return o;
fail:
  free(o);
  return NULL;
}

void gba_clear(Gba *g, int index) {
  for (int i = 0; i < GBA_W * GBA_H; i++) g->scr[i] = index;
}

void gba_load_pal(Gba *g, int index, const uint8_t *p, int count) {
  for (int i = 0; i < count && index + i < 512; i++) g->pal[index + i] = p[i * 2] | p[i * 2 + 1] << 8;
}

static inline int tile_px(const uint8_t *t, int x, int y) {
  uint8_t b = t[y * 4 + x / 2];
  return x & 1 ? b >> 4 : b & 15;
}

void gba_tilemap(Gba *g, const uint8_t *tiles, int ntiles, const uint16_t *map, bool opaque) {
  for (int ty = 0; ty < 20; ty++)
    for (int tx = 0; tx < 30; tx++) {
      uint16_t e = map[ty * 32 + tx];
      int t = e & 0x3FF, bank = e >> 12;
      bool hf = e & 0x400, vf = e & 0x800;
      if (t >= ntiles) continue;
      const uint8_t *tp = tiles + t * 32;
      for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++) {
          int c = tile_px(tp, hf ? 7 - x : x, vf ? 7 - y : y);
          if (c || opaque) g->scr[(ty * 8 + y) * GBA_W + tx * 8 + x] = c ? bank * 16 + c : 0;
        }
    }
}

void gba_window(Gba *g, const Win *w, int tile_x, int tile_y, int bank) {
  for (int y = 0; y < w->h; y++) {
    int sy = tile_y * 8 + y;
    if (sy < 0 || sy >= GBA_H) continue;
    for (int x = 0; x < w->w; x++) {
      int sx = tile_x * 8 + x, c = w->px[y][x];
      if (c && sx >= 0 && sx < GBA_W) g->scr[sy * GBA_W + sx] = bank * 16 + c;
    }
  }
}

void gba_sprite(Gba *g, const uint8_t *tiles, int wt, int ht, int x0, int y0, int bank) {
  for (int y = 0; y < ht * 8; y++) {
    int sy = y0 + y;
    if (sy < 0 || sy >= GBA_H) continue;
    for (int x = 0; x < wt * 8; x++) {
      int sx = x0 + x;
      if (sx < 0 || sx >= GBA_W) continue;
      int c = tile_px(tiles + ((y / 8) * wt + x / 8) * 32, x & 7, y & 7);
      if (c) g->scr[sy * GBA_W + sx] = 256 + bank * 16 + c;
    }
  }
}

void gba_rgba(const Gba *g, uint32_t *out) {
  uint32_t lut[512];
  for (int i = 0; i < 512; i++) {
    uint16_t c = g->pal[i];
    int r = c & 31, gg = c >> 5 & 31, b = c >> 10 & 31;
    lut[i] = (uint32_t)(r << 3 | r >> 2) << 24 | (gg << 3 | gg >> 2) << 16 | (b << 3 | b >> 2) << 8 | 0xFF;
  }
  for (int i = 0; i < GBA_W * GBA_H; i++) out[i] = lut[g->scr[i] & 511];
}

// ---- windows
void win_init(Win *w, int wt, int ht, uint8_t fill) {
  w->w = wt * 8, w->h = ht * 8;
  memset(w->px, fill, sizeof w->px);
}
void win_tile(Win *w, const uint8_t *t, int tx, int ty) {
  for (int y = 0; y < 8; y++)
    for (int x = 0; x < 8; x++) {
      int px = tx * 8 + x, py = ty * 8 + y;
      if (px < w->w && py < w->h) w->px[py][px] = tile_px(t, x, y);
    }
}
void win_rect(Win *w, uint8_t c, int x, int y, int wd, int ht) {
  for (int j = y; j < y + ht && j < w->h; j++)
    for (int i = x; i < x + wd && i < w->w; i++)
      if (i >= 0 && j >= 0) w->px[j][i] = c;
}

// ---- Gen 3 Latin fonts: 2 bpp glyphs of 2x2 tiles, one u16 per 8-pixel row (high byte = left half)
static uint32_t font_glyphs_[FONT_COUNT], font_widths_[FONT_COUNT];
static int font_h_[FONT_COUNT] = {13, 15, 15}, font_line_[FONT_COUNT] = {13, 16, 16};
void gba_font(int f, uint32_t glyphs, uint32_t widths, int height, int line) {
  font_glyphs_[f] = glyphs, font_widths_[f] = widths, font_h_[f] = height, font_line_[f] = line;
}
static int glyph_w(int font, int c) {
  const uint8_t *p = font_widths_[font] ? rom(font_widths_[font] + c, 1) : NULL;
  return p ? *p : 0;
}
int text_width(int font, const uint8_t *s) {
  int w = 0, best = 0;
  for (; *s != 0xFF; s++) {
    if (*s == 0xFE) best = w > best ? w : best, w = 0;
    else if (*s == 0xFC && s[1]) {
      if (s[1] == 0x11) w += s[2];
      else if (s[1] == 0x13) w = s[2];
      s += s[1] == 0x11 || s[1] == 0x13 || s[1] == 0x12 ? 2 : 1;
    } else if (*s == 0xF9 && s[1] != 0xFF) w += glyph_w(font, 0x100 | *++s);
    else if (*s < 0xF7) w += glyph_w(font, *s);
  }
  return w > best ? w : best;
}
static void glyph(Win *w, int font, int c, int x, int y, const uint8_t col[3]) {
  int gw = glyph_w(font, c);
  const uint8_t *g = font_glyphs_[font] ? rom(font_glyphs_[font] + c * 64, 64) : NULL;
  if (!g) return;
  for (int row = 0; row < font_h_[font]; row++)
    for (int px = 0; px < gw && px < 16; px++) {
      int tile = (row >= 8) * 2 + (px >= 8);
      const uint8_t *r = g + tile * 16 + (row & 7) * 2;
      int half = px & 7, v = half < 4 ? r[1] >> (6 - half * 2) & 3 : r[0] >> (6 - (half - 4) * 2) & 3;
      int c2 = v == 1 ? col[1] : v == 2 ? col[2] : col[0];
      int xx = x + px, yy = y + row;
      if (c2 && xx >= 0 && yy >= 0 && xx < w->w && yy < w->h) w->px[yy][xx] = c2;
    }
}
int win_text(Win *w, int font, int x, int y, const uint8_t col[3], const uint8_t *s) {
  int x0 = x;
  for (; *s != 0xFF; s++) {
    if (*s == 0xFE) { x = x0, y += font_line_[font]; continue; }
    if (*s == 0xFC) {
      if (s[1] == 0x11) x += s[2];
      else if (s[1] == 0x13) x = x0 + s[2];
      if (s[1] == 0xFF) break;
      s += s[1] == 0x11 || s[1] == 0x12 || s[1] == 0x13 ? 2 : 1;
      continue;
    }
    if (*s == 0xF9) {
      if (s[1] == 0xFF) break;
      int c = 0x100 | *++s;
      glyph(w, font, c, x, y, col);
      x += glyph_w(font, c);
      continue;
    }
    if (*s >= 0xF7) continue;
    glyph(w, font, *s, x, y, col);
    x += glyph_w(font, *s);
  }
  return x;
}

void gba_frame(Gba *g, uint32_t frames, int type, int left, int top, int w, int h, int bank) {
  uint8_t fp[8], tiles[9 * 32], pal[32];
  if (type < 0 || type >= 20) type = 0;
  if (!rom_copy(frames + type * 8, fp, 8)) return;
  uint32_t ta = fp[0] | fp[1] << 8 | fp[2] << 16 | (uint32_t)fp[3] << 24, pa = fp[4] | fp[5] << 8 | fp[6] << 16 | (uint32_t)fp[7] << 24;
  if (!rom_copy(ta, tiles, sizeof tiles) || !rom_copy(pa, pal, 32)) return;
  gba_load_pal(g, bank * 16, pal, 16);
  static Win f;
  win_init(&f, w + 2, h + 2, 0);
  for (int y = 0; y < h + 2; y++)
    for (int x = 0; x < w + 2; x++) {
      int t = (y == 0 ? 0 : y == h + 1 ? 6 : 3) + (x == 0 ? 0 : x == w + 1 ? 2 : 1);
      if (t != 4) win_tile(&f, tiles + t * 32, x, y);
    }
  gba_window(g, &f, left - 1, top - 1, bank);
}

void gba_affine(Gba *g, const uint8_t *tiles8, int ntiles, const uint8_t *map, int map_w) {
  for (int y = 0; y < GBA_H; y++)
    for (int x = 0; x < GBA_W; x++) {
      int t = map[(y / 8) * map_w + x / 8];
      if (t >= ntiles) continue;
      int c = tiles8[t * 64 + (y & 7) * 8 + (x & 7)];
      if (c) g->scr[y * GBA_W + x] = c;
    }
}
