// frieNDS companion: a tiny GBA-style 2D renderer (tiles, tilemaps, windows, sprites, the Gen 3 fonts).
// All graphics come from the player's own ROM at run time; nothing from the game is stored in frieNDS.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define GBA_W 240
#define GBA_H 160
enum { FONT_SMALL, FONT_NORMAL, FONT_NARROW, FONT_COUNT };

typedef struct {
  uint16_t pal[512];             // BGR555: 0-255 background banks, 256-511 sprite banks
  uint16_t scr[GBA_W * GBA_H];   // composed screen, palette indices
} Gba;

typedef struct {
  uint8_t px[20 * 8][30 * 8];    // one 4 bpp colour index per byte
  int w, h;                      // in pixels
} Win;

bool rom_copy(uint32_t addr, void *out, int n);
uint8_t *lz77_rom(uint32_t addr, int *size); // malloc'd, NULL if the data is not LZ77 or cannot be read

void gba_clear(Gba *g, int index);
// a 32x32 tilemap of 4 bpp tiles (GBA screen entries); colour 0 is drawn only when opaque
void gba_tilemap(Gba *g, const uint8_t *tiles, int ntiles, const uint16_t *map, bool opaque);
void gba_window(Gba *g, const Win *w, int tile_x, int tile_y, int bank);
// sprite with 1D tile mapping, top-left corner at x,y, wt x ht tiles
void gba_sprite(Gba *g, const uint8_t *tiles, int wt, int ht, int x, int y, int bank);
void gba_load_pal(Gba *g, int index, const uint8_t *bgr555, int count);
void gba_rgba(const Gba *g, uint32_t *out); // 0xRRGGBBFF

void win_init(Win *w, int wt, int ht, uint8_t fill);
void win_tile(Win *w, const uint8_t *tile, int tx, int ty);
void win_rect(Win *w, uint8_t c, int x, int y, int wd, int ht);
// colours = {background, foreground, shadow}; background 0 leaves the window as it is
int win_text(Win *w, int font, int x, int y, const uint8_t colors[3], const uint8_t *s);
int text_width(int font, const uint8_t *s);
void gba_font(int font, uint32_t glyphs, uint32_t widths, int height, int line);
// text: 0xFF ends; 0xFE new line; 0xFC 0x11 n moves right n pixels; 0xFC 0x13 n moves to n; 0xF9 c draws extra glyph 0x100+c
// a 3x3-tile window frame from the game's frame table ({tiles, palette} per frame type) around a window, palette bank 'bank'
void gba_frame(Gba *g, uint32_t frames, int type, int left, int top, int w, int h, int bank);
// 8 bpp affine background (one byte per map entry), identity transform, no scroll
void gba_affine(Gba *g, const uint8_t *tiles8, int ntiles, const uint8_t *map, int map_w);
