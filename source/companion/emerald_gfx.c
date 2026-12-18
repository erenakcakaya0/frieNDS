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

// ================================================================ trainer card (front side, as from the name in the START menu)
// trainer_card.c: BG2 background, BG0 card, BG3 stars and badges (+ trainer picture), BG1 the text window
#define TC_GFX 0x08dd1ab8         // gHoennTrainerCard_Gfx, LZ77
#define TC_BG_MAP 0x08dd1f78      // gHoennTrainerCardBg_Tilemap, LZ77, 30x20
#define TC_FRONT_MAP 0x08dd2010   // gHoennTrainerCardFront_Tilemap, LZ77, 30x20
#define TC_BADGES 0x0856f5cc      // sHoennTrainerCardBadges_Gfx, LZ77, 16x2 tiles
#define TC_BADGES_PAL 0x0856f4ec
#define TC_STAR_PAL 0x0856f52c
#define TC_FEMALE_PAL 0x0856f4ac
#define TRAINER_PIC_BRENDAN 0x08d6170c // gTrainerFrontPic_Brendan, LZ77 64x64
#define TRAINER_PAL_BRENDAN 0x08d61a30 // LZ77
#define TRAINER_PIC_MAY 0x08d61a58
#define TRAINER_PAL_MAY 0x08d61d58
#define TEXT_TC_NAME 0x085ecf71
#define TEXT_TC_IDNO 0x085ecf78
#define TEXT_TC_MONEY 0x085ecf7e
#define TEXT_TC_DEX 0x085ecf86
#define TEXT_TC_TIME 0x085ecf99
#define TEXT_YEN_VAR 0x085e969c
static const uint32_t TC_PALS[5] = {0x08dd1a58, 0x0856f1ac, 0x0856f26c, 0x0856f32c, 0x0856f3ec}; // green, bronze, copper, silver, gold

static struct {
  int state;
  uint8_t *tiles; // card tiles 0-191, badge tiles from 192
  int ntiles;
  uint16_t bg[20 * 30], front[20 * 30];
  uint8_t pals[5][96], badge_pal[32], star_pal[32], female_pal[32], std_pal[32];
  uint8_t *pic[2];
  uint8_t pic_pal[2][32];
  uint8_t t_name[16], t_id[16], t_money[16], t_dex[16], t_time[16], t_yen[8];
} C;

static bool card_load(void) {
  if (C.state) return C.state > 0;
  C.state = -1;
  emerald_fonts();
  int n = 0, nb = 0;
  uint8_t *card = lz77_rom(TC_GFX, &n), *badges = lz77_rom(TC_BADGES, &nb);
  uint8_t *bg = lz(TC_BG_MAP, sizeof C.bg), *fr = lz(TC_FRONT_MAP, sizeof C.front);
  for (int g = 0; g < 2; g++) {
    int k = 0;
    C.pic[g] = lz77_rom(g ? TRAINER_PIC_MAY : TRAINER_PIC_BRENDAN, &k);
    if (C.pic[g] && k < 64 * 32) free(C.pic[g]), C.pic[g] = NULL;
    uint8_t *p = lz(g ? TRAINER_PAL_MAY : TRAINER_PAL_BRENDAN, 32);
    if (p) memcpy(C.pic_pal[g], p, 32), free(p);
  }
  bool ok = card && badges && bg && fr && n >= 32 && nb >= 32 * 32 && n <= 192 * 32;
  if (ok) {
    C.ntiles = 192 + nb / 32;
    C.tiles = calloc(C.ntiles, 32);
    memcpy(C.tiles, card, n);
    memcpy(C.tiles + 192 * 32, badges, nb);
    memcpy(C.bg, bg, sizeof C.bg);
    memcpy(C.front, fr, sizeof C.front);
    for (int i = 0; i < 5 && ok; i++) ok = rom_copy(TC_PALS[i], C.pals[i], 96);
    ok = ok && rom_copy(TC_BADGES_PAL, C.badge_pal, 32) && rom_copy(TC_STAR_PAL, C.star_pal, 32) &&
         rom_copy(TC_FEMALE_PAL, C.female_pal, 32) && rom_copy(STD_MENU_PAL, C.std_pal, 32) &&
         rom_str(TEXT_TC_NAME, C.t_name, sizeof C.t_name) && rom_str(TEXT_TC_IDNO, C.t_id, sizeof C.t_id) &&
         rom_str(TEXT_TC_MONEY, C.t_money, sizeof C.t_money) && rom_str(TEXT_TC_DEX, C.t_dex, sizeof C.t_dex) &&
         rom_str(TEXT_TC_TIME, C.t_time, sizeof C.t_time) && rom_str(TEXT_YEN_VAR, C.t_yen, sizeof C.t_yen);
  }
  free(card), free(badges), free(bg), free(fr);
  return (C.state = ok ? 1 : -1) > 0;
}

static uint8_t *cat(uint8_t *o, const uint8_t *s) {
  while (*s != 0xFF) *o++ = *s++;
  return o;
}

bool card_gfx_render(const Game *G, uint32_t *out) {
  if (!card_load()) return false;
  static Gba g;
  static uint16_t map[32 * 32];
  int fem = G->gender == 1, stars = G->game_clear ? 1 : 0; // the other stars need game statistics that are not read yet
  memset(g.pal, 0, sizeof g.pal);
  gba_load_pal(&g, 0, C.pals[stars], 48);
  if (fem) gba_load_pal(&g, 16, C.female_pal, 16);
  gba_load_pal(&g, 3 * 16, C.badge_pal, 16);
  gba_load_pal(&g, 4 * 16, C.star_pal, 16);
  gba_load_pal(&g, 15 * 16, C.std_pal, 16);
  gba_clear(&g, 0);
  for (int pass = 0; pass < 2; pass++) { // BG2 background, then BG0 card
    const uint16_t *src = pass ? C.front : C.bg;
    for (int y = 0; y < 32; y++)
      for (int x = 0; x < 32; x++) map[y * 32 + x] = y < 20 ? (x < 30 ? src[y * 30 + x] : src[0]) : 0;
    gba_tilemap(&g, C.tiles, C.ntiles, map, pass == 0);
  }
  memset(map, 0, sizeof map); // BG3: stars (tile 143) and badges (tiles from 192)
  for (int i = 0; i < stars; i++) map[7 * 32 + 15 + i] = 143 | 4 << 12;
  for (int i = 0; i < 8; i++) {
    if (!(G->badges >> i & 1)) continue;
    int x = 4 + 3 * i, t = 192 + 2 * i;
    map[15 * 32 + x] = t | 3 << 12, map[15 * 32 + x + 1] = (t + 1) | 3 << 12;
    map[16 * 32 + x] = (t + 16) | 3 << 12, map[16 * 32 + x + 1] = (t + 17) | 3 << 12;
  }
  gba_tilemap(&g, C.tiles, C.ntiles, map, false);
  if (C.pic[fem]) { // WIN_TRAINER_PIC at tile (19, 5), picture 1 pixel in
    gba_load_pal(&g, 256, C.pic_pal[fem], 16);
    gba_sprite(&g, C.pic[fem], 8, 8, 19 * 8 + 1, 5 * 8, 0);
  }
  // BG1: WIN_CARD_TEXT at tile (1, 1), 28x18 tiles; dark grey text with light grey shadow
  static const uint8_t COL[3] = {0, 2, 3};
  static Win w;
  win_init(&w, 28, 18, 0);
  uint8_t b[48], *o;
  o = cat(b, C.t_name), o = cat(o, G->name_raw), *o = 0xFF;
  win_text(&w, FONT_NORMAL, 16, 33, COL, b);
  o = cat(b, C.t_id), o = num(o, G->tid, 5, 2), *o = 0xFF;
  win_text(&w, FONT_NORMAL, (96 - text_width(FONT_NORMAL, b)) / 2 + 120, 9, COL, b);
  win_text(&w, FONT_NORMAL, 16, 57, COL, C.t_money);
  o = b;
  for (const uint8_t *s = C.t_yen; *s != 0xFF; s++) // "¥{STR_VAR_1}"
    if (s[0] == 0xFD) o = num(o, G->money > 999999 ? 999999 : G->money, 6, 0), s++;
    else *o++ = *s;
  *o = 0xFF;
  win_text(&w, FONT_NORMAL, 128 - text_width(FONT_NORMAL, b), 57, COL, b);
  if (G->has_dex) {
    win_text(&w, FONT_NORMAL, 16, 73, COL, C.t_dex);
    o = num(b, G->owned, 3, 0), *o = 0xFF;
    win_text(&w, FONT_NORMAL, 128 - text_width(FONT_NORMAL, b), 73, COL, b);
  }
  win_text(&w, FONT_NORMAL, 16, 89, COL, C.t_time);
  const uint8_t colon[2] = {0xF0, 0xFF};
  int cw = text_width(FONT_NORMAL, colon), x = 128 - (cw + 30);
  o = num(b, G->hours > 999 ? 999 : G->hours, 3, 1), *o = 0xFF;
  win_text(&w, FONT_NORMAL, x, 89, COL, b);
  win_text(&w, FONT_NORMAL, x + 18, 89, COL, colon);
  o = num(b, G->minutes > 59 ? 59 : G->minutes, 2, 2), *o = 0xFF;
  win_text(&w, FONT_NORMAL, x + 18 + cw, 89, COL, b);
  gba_window(&g, &w, 1, 1, 15);
  gba_rgba(&g, out);
  return true;
}
