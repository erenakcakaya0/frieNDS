// frieNDS companion: Emerald's bag and Town Map, rebuilt at run time from the graphics in the player's ROM
// (US Emerald addresses from the pret/pokeemerald symbol map; layout numbers follow item_menu.c and field_region_map.c).
#include <stdlib.h>
#include <string.h>
#include "emerald.h"
#include "gba.h"
#include "party_gfx.h"

#define ITEMS_TABLE 0x085839A0 // struct Item [377], 44 bytes
#define ITEM_ICONS 0x08614410  // {gfx, palette} LZ77, [378]: the last one is the "return" arrow
#define BAG_BG_GFX 0x08d9a620
#define BAG_BG_MAP 0x08d9a88c
#define BAG_PAL_MALE 0x08d9a588
#define BAG_PAL_FEMALE 0x08d9a5d4
#define BAG_TILES_MALE 0x08d98e84
#define BAG_TILES_FEMALE 0x08d99a00
#define BAG_SPRITE_PAL 0x08d9a560
#define BAG_HM_ICON 0x08dc6378
#define POCKET_NAMES 0x085e91fc
#define TEXT_CLOSE_BAG 0x085e8db4
#define TEXT_RETURN_TO 0x085e91c0
#define RETURN_TO_STRINGS 0x085e9180
#define MOVE_NAMES_ 0x0831977c
#define TMHM_MOVES_ 0x08616040

#define MAP_BG_PAL 0x0859f73c
#define MAP_BG_GFX 0x0859f77c
#define MAP_BG_MAP 0x085a04e0
#define MAP_ICON_BRENDAN 0x085a084c
#define MAP_ICON_BRENDAN_PAL 0x085a082c
#define MAP_ICON_MAY 0x085a08ec
#define MAP_ICON_MAY_PAL 0x085a08cc
#define MAP_CURSOR 0x0859f60c
#define MAP_CURSOR_PAL 0x0859f5ec
#define MAP_LAYOUT 0x085a096c // [15][28] map sections
#define REGION_ENTRIES 0x085A147C
#define TEXT_HOENN 0x085ee8f1
#define MAPSEC_NONE 0xD5

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t ptr_at(uint32_t a) {
  uint8_t b[4];
  if (!rom_copy(a, b, 4)) return 0;
  uint32_t v = rd32(b);
  return v >= 0x08000000 && v < 0x0A000000 ? v : 0;
}
// a 0xFF-terminated game string, at most n bytes
static bool rom_str(uint32_t a, uint8_t *o, int n) {
  if (!a || !rom_copy(a, o, n)) return false;
  o[n - 1] = 0xFF;
  return true;
}
static void *lz(uint32_t a, int want) {
  int n = 0;
  uint8_t *p = a ? lz77_rom(a, &n) : NULL;
  if (p && n < want) free(p), p = NULL;
  return p;
}
static uint8_t *num(uint8_t *o, int v, int digits, int pad) { // pad: 0 none, 1 spacers (right align), 2 zeros
  char b[8];
  int n = 0;
  if (v < 0) v = 0;
  do b[n++] = v % 10, v /= 10;
  while (v && n < 7);
  for (int i = n; pad && i < digits; i++) *o++ = pad == 2 ? 0xA1 : 0x77;
  while (n) *o++ = 0xA1 + b[--n];
  return o;
}
static void blit16(Win *w, const uint8_t *tiles, int x, int y) { // 2x2 tiles, colour 0 left out
  for (int j = 0; j < 16; j++)
    for (int i = 0; i < 16; i++) {
      const uint8_t *t = tiles + ((j / 8) * 2 + i / 8) * 32;
      uint8_t b = t[(j & 7) * 4 + (i & 7) / 2];
      int c = i & 1 ? b >> 4 : b & 15, xx = x + i, yy = y + j;
      if (c && xx >= 0 && yy >= 0 && xx < w->w && yy < w->h) w->px[yy][xx] = c;
    }
}

// ================================================================ bag
static struct {
  int state;
  uint8_t *bg;
  int bg_n;
  uint16_t map[32 * 32];
  uint8_t pal[2][64];
  uint8_t *bag[2];
  uint8_t bag_pal[32], hm[128], std_pal[32];
  uint8_t pocket_name[5][16], close[16], ret[64];
} B;

static bool bag_load(void) {
  if (B.state) return B.state > 0;
  B.state = -1;
  emerald_fonts();
  int n = 0;
  B.bg = lz77_rom(BAG_BG_GFX, &n);
  if (!B.bg || n < 32) return false;
  B.bg_n = n / 32;
  uint8_t *m = lz(BAG_BG_MAP, 0x800), *pm = lz(BAG_PAL_MALE, 64), *pf = lz(BAG_PAL_FEMALE, 64), *bp = lz(BAG_SPRITE_PAL, 32);
  B.bag[0] = lz(BAG_TILES_MALE, 384 * 32);
  B.bag[1] = lz(BAG_TILES_FEMALE, 384 * 32);
  bool ok = m && pm && pf && bp && B.bag[0] && B.bag[1];
  if (ok) {
    for (int i = 0; i < 32 * 32; i++) B.map[i] = m[i * 2] | m[i * 2 + 1] << 8;
    memcpy(B.pal[0], pm, 64), memcpy(B.pal[1], pf, 64), memcpy(B.bag_pal, bp, 32);
  }
  free(m), free(pm), free(pf), free(bp);
  if (!ok || !rom_copy(BAG_HM_ICON, B.hm, 128) || !rom_copy(STD_MENU_PAL, B.std_pal, 32)) return false;
  for (int i = 0; i < 5; i++)
    if (!rom_str(ptr_at(POCKET_NAMES + i * 4), B.pocket_name[i], 16)) return false;
  // "Return to\n{STR_VAR_1}." with "the field"
  uint8_t fmt[32], field[32];
  if (!rom_str(TEXT_CLOSE_BAG, B.close, 16)) return false;
  if (!rom_str(TEXT_RETURN_TO, fmt, 32) || !rom_str(ptr_at(RETURN_TO_STRINGS), field, 32)) fmt[0] = 0xFF; // only the Cancel text
  int k = 0;
  for (int i = 0; fmt[i] != 0xFF && k < 60; i++) {
    if (fmt[i] == 0xFD && fmt[i + 1] == 0x02) {
      for (int j = 0; field[j] != 0xFF && k < 60; j++) B.ret[k++] = field[j];
      i++;
    } else
      B.ret[k++] = fmt[i];
  }
  B.ret[k] = 0xFF;
  B.state = 1;
  return true;
}

static const int POCKET_FRAME[POCKET_COUNT] = {64, 192, 256, 320, 128}; // bag sprite frame (tile) per pocket

int bag_gfx_rows(const Game *g, int pocket) { return pocket >= 0 && pocket < POCKET_COUNT ? g->pocket_n[pocket] + 1 : 1; }

static void item_name_str(int pocket, uint16_t id, uint8_t *o) { // GetItemNameFromPocket
  uint8_t name[16], *e = o;
  if (pocket == POCKET_TMHM && id >= 289 && id <= 346) {
    uint8_t mv[2], mn[14];
    rom_copy(TMHM_MOVES_ + (id - 289) * 2, mv, 2);
    if (!rom_str(MOVE_NAMES_ + (mv[0] | mv[1] << 8) * 13, mn, 13)) mn[0] = 0xFF;
    if (id >= 339) { // HM
      *e++ = 0xFC, *e++ = 0x13, *e++ = 17;
      e = num(e, id - 339 + 1, 1, 2);
      *e++ = 0xFC, *e++ = 0x11, *e++ = 5;
    } else {
      *e++ = 0xF9, *e++ = 0x08;
      e = num(e, id - 289 + 1, 2, 2);
      *e++ = 0xFC, *e++ = 0x11, *e++ = 7;
    }
    for (int i = 0; mn[i] != 0xFF && i < 13; i++) *e++ = mn[i];
  } else {
    if (pocket == POCKET_BERRIES && id >= 133) {
      *e++ = 0xF9, *e++ = 0x08;
      e = num(e, id - 133 + 1, 2, 2);
      *e++ = 0xFC, *e++ = 0x11, *e++ = 7;
    }
    if (rom_str(ITEMS_TABLE + id * 44, name, 15))
      for (int i = 0; name[i] != 0xFF && i < 14; i++) *e++ = name[i];
  }
  *e = 0xFF;
}

bool bag_gfx_render(const Game *G, int pocket, int sel, int scroll, unsigned tick, uint32_t *out) {
  (void)tick;
  if (!bag_load() || pocket < 0 || pocket >= POCKET_COUNT) return false;
  static Gba g;
  memset(g.pal, 0, sizeof g.pal);
  int female = G->gender == 1;
  gba_load_pal(&g, 0, B.pal[female], 32);
  gba_load_pal(&g, 15 * 16, B.std_pal, 16);
  // BG2: the bag screen, with the five pocket squares
  static uint16_t map[32 * 32];
  memcpy(map, B.map, sizeof map);
  for (int i = 0; i < POCKET_COUNT; i++) map[3 * 32 + 5 + i] = i == pocket ? 0x102B : 0x1017;
  gba_tilemap(&g, B.bg, B.bg_n, map, true);
  // BG0: pocket name, item list, description
  static const uint8_t NORMAL[3] = {0, 1, 3}, NAME[3] = {0, 1, 4};
  static Win w;
  win_init(&w, 8, 2, 0);
  win_text(&w, FONT_NORMAL, (64 - text_width(FONT_NORMAL, B.pocket_name[pocket])) / 2, 1, NAME, B.pocket_name[pocket]);
  gba_window(&g, &w, 4, 1, 1);
  int rows = bag_gfx_rows(G, pocket);
  if (scroll > rows - 8) scroll = rows - 8;
  if (scroll < 0) scroll = 0;
  if (sel >= rows) sel = rows - 1;
  if (sel < 0) sel = 0;
  win_init(&w, 15, 16, 0);
  uint8_t s[48];
  for (int r = 0; r < 8 && scroll + r < rows; r++) {
    int i = scroll + r, y = r * 16 + 1;
    if (i == rows - 1) {
      win_text(&w, FONT_NARROW, 8, y, NORMAL, B.close);
    } else {
      const Slot *sl = &G->pocket[pocket][i];
      item_name_str(pocket, sl->id, s);
      if (sl->id >= 339 && sl->id <= 346) blit16(&w, B.hm, 8, y - 1);
      win_text(&w, FONT_NARROW, 8, y, NORMAL, s);
      const uint8_t *imp = rom(ITEMS_TABLE + sl->id * 44 + 24, 1);
      if (pocket == POCKET_BERRIES || (pocket != POCKET_KEY && !(imp && *imp))) {
        uint8_t *e = s;
        *e++ = 0xB9; // ×
        e = num(e, sl->qty, pocket == POCKET_BERRIES ? 3 : 2, 1);
        *e = 0xFF;
        win_text(&w, FONT_NARROW, 119 - text_width(FONT_NARROW, s), y, NORMAL, s);
      }
    }
    if (i == sel) {
      s[0] = 0xEF, s[1] = 0xFF; // ▶
      win_text(&w, FONT_NORMAL, 0, y, NORMAL, s);
    }
  }
  gba_window(&g, &w, 14, 2, 1);
  win_init(&w, 14, 6, 0);
  uint8_t desc[128];
  uint16_t sel_id = sel < rows - 1 ? G->pocket[pocket][sel].id : 0xFFFF;
  if (sel_id == 0xFFFF)
    win_text(&w, FONT_NORMAL, 3, 1, NORMAL, B.ret);
  else if (rom_str(ptr_at(ITEMS_TABLE + sel_id * 44 + 20), desc, sizeof desc))
    win_text(&w, FONT_NORMAL, 3, 1, NORMAL, desc);
  gba_window(&g, &w, 0, 13, 1);
  // sprites: the bag (frame per pocket) and the selected item's icon
  gba_load_pal(&g, 256, B.bag_pal, 16);
  gba_sprite(&g, B.bag[female] + POCKET_FRAME[pocket] * 32, 8, 8, 68 - 32, 66 - 32, 0);
  int icon = sel_id == 0xFFFF ? 377 : sel_id < 377 ? sel_id : 0;
  uint8_t *ig = lz(ptr_at(ITEM_ICONS + icon * 8), 9 * 32), *ip = lz(ptr_at(ITEM_ICONS + icon * 8 + 4), 32);
  if (ig && ip) {
    gba_load_pal(&g, 256 + 16, ip, 16);
    gba_sprite(&g, ig, 3, 3, 24 - 16, 88 - 16, 1);
  }
  free(ig), free(ip);
  gba_rgba(&g, out);
  return true;
}

int bag_gfx_hit(int x, int y, int *row) {
  if (x >= 112 && x < 232 && y >= 16 && y < 144) return *row = (y - 16) / 16, 1;
  if (x >= 40 && x < 80 && y >= 22 && y < 34) return 10 + (x - 40) / 8;
  if (x >= 28 && x < 108 && y >= 6 && y < 102) return x < 68 ? 2 : 3;
  return 0;
}

// ================================================================ Town Map
static struct {
  int state;
  uint8_t *tiles;
  int ntiles;
  uint8_t map[64 * 64];
  uint8_t pal[64], icon[2][128], icon_pal[2][32], cursor_pal[32], std_pal[32], layout[15 * 28], hoenn[16];
  uint8_t *cursor;
} M;

static bool map_load(void) {
  if (M.state) return M.state > 0;
  M.state = -1;
  emerald_fonts();
  int n = 0;
  M.tiles = lz77_rom(MAP_BG_GFX, &n);
  if (!M.tiles || n < 64) return false;
  M.ntiles = n / 64;
  uint8_t *m = lz(MAP_BG_MAP, 64 * 64);
  M.cursor = lz(MAP_CURSOR, 8 * 32);
  if (!m || !M.cursor) return free(m), false;
  memcpy(M.map, m, sizeof M.map);
  free(m);
  return (M.state = rom_copy(MAP_BG_PAL, M.pal, 64) && rom_copy(MAP_ICON_BRENDAN, M.icon[0], 128) &&
                            rom_copy(MAP_ICON_MAY, M.icon[1], 128) && rom_copy(MAP_ICON_BRENDAN_PAL, M.icon_pal[0], 32) &&
                            rom_copy(MAP_ICON_MAY_PAL, M.icon_pal[1], 32) && rom_copy(MAP_CURSOR_PAL, M.cursor_pal, 32) &&
                            rom_copy(STD_MENU_PAL, M.std_pal, 32) && rom_copy(MAP_LAYOUT, M.layout, sizeof M.layout) &&
                            rom_str(TEXT_HOENN, M.hoenn, sizeof M.hoenn)
                        ? 1
                        : -1) > 0;
}

static int mapsec_at(int x, int y) {
  if (x < 1 || x > 28 || y < 2 || y > 16) return MAPSEC_NONE;
  return M.layout[(y - 2) * 28 + x - 1];
}

bool map_gfx_cell(int x, int y, int *cx, int *cy) {
  int a = x / 8, b = y / 8;
  if (a < 1 || a > 28 || b < 2 || b > 16) return false;
  *cx = a, *cy = b;
  return true;
}

bool map_gfx_render(const Game *G, int cx, int cy, unsigned tick, uint32_t *out) {
  if (!map_load()) return false;
  static Gba g;
  memset(g.pal, 0, sizeof g.pal);
  gba_clear(&g, 0);
  gba_load_pal(&g, 7 * 16, M.pal, 32);
  gba_load_pal(&g, 15 * 16, M.std_pal, 16);
  gba_affine(&g, M.tiles, M.ntiles, M.map, 64);
  bool player = G->map_cx > 0 && G->map_cy > 0;
  if (cx < 0) cx = G->map_cx, cy = G->map_cy;
  // BG0: the title and the name of the place under the cursor, in the player's chosen frame
  static const uint8_t COL[3] = {1, 2, 3};
  static Win w;
  gba_frame(&g, WINDOW_FRAMES, G->frame_type, 22, 1, 7, 2, 13);
  win_init(&w, 7, 2, 1);
  win_text(&w, FONT_NORMAL, (56 - text_width(FONT_NORMAL, M.hoenn)) / 2, 1, COL, M.hoenn);
  gba_window(&g, &w, 22, 1, 15);
  gba_frame(&g, WINDOW_FRAMES, G->frame_type, 17, 17, 12, 2, 13);
  win_init(&w, 12, 2, 1);
  int ms = cx > 0 ? mapsec_at(cx, cy) : MAPSEC_NONE;
  if (ms != MAPSEC_NONE) {
    uint8_t name[24];
    if (rom_str(ptr_at(REGION_ENTRIES + ms * 8 + 4), name, sizeof name)) win_text(&w, FONT_NORMAL, 0, 1, COL, name);
  }
  gba_window(&g, &w, 17, 17, 15);
  // sprites: the player's head, then the blinking cursor
  int fem = G->gender == 1, special = G->mapsec == 0xC8 || G->mapsec == 0xC9 || G->mapsec == 0xD3; // event islands: no icon
  if (player && !special) {
    gba_load_pal(&g, 256, M.icon_pal[fem], 16);
    gba_sprite(&g, M.icon[fem], 2, 2, G->map_cx * 8 + 4 - 8, G->map_cy * 8 + 4 - 8, 0);
  }
  if (cx > 0) {
    gba_load_pal(&g, 256 + 16, M.cursor_pal, 16);
    gba_sprite(&g, M.cursor + ((tick / 20) & 1) * 4 * 32, 2, 2, cx * 8 + 4 - 8, cy * 8 + 4 - 8, 1);
  }
  gba_rgba(&g, out);
  return true;
}
