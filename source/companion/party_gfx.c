// frieNDS companion: Emerald's own party screen, rebuilt at run time from the graphics in the player's ROM
// (US Emerald addresses from the pret/pokeemerald symbol map). Layout numbers follow the game's party menu.
#include <stdlib.h>
#include <string.h>
#include "emerald.h"
#include "gba.h"
#include "party_gfx.h"


#define BG_GFX 0x08d967ec
#define BG_PAL 0x08d96ab4
#define BG_MAP 0x08d96ba0
#define BALL_GFX 0x08d96cd8
#define BALL_PAL 0x08d96f6c
#define STATUS_GFX 0x08d96f90
#define STATUS_PAL 0x08d97188
#define HOLD_GFX 0x08615e30
#define HOLD_PAL 0x08615e70
#define SLOT_MAIN 0x08615988
#define SLOT_MAIN_NOHP 0x086159ce
#define SLOT_WIDE 0x08615a14
#define SLOT_WIDE_NOHP 0x08615a4a
#define SLOT_WIDE_EMPTY 0x08615a80
#define FONT_SMALL_GLYPHS 0x08633ce4
#define FONT_SMALL_WIDTHS 0x0863bce4
#define FONT_NORMAL_GLYPHS 0x0864c2e4
#define FONT_NORMAL_WIDTHS 0x086542e4
#define FONT_NARROW_GLYPHS 0x0863bee4
#define FONT_NARROW_WIDTHS 0x08643ee4
#define TEXT_CHOOSE_MON 0x085e9e43
#define TEXT_CANCEL 0x085e8cf0
#define TEXT_USE_ON_WHICH 0x085e9e79
#define MON_ICONS 0x0857BCA8
#define MON_ICON_PAL_IDX 0x0857C388
#define MON_ICON_PALS 0x0857C540

void emerald_fonts(void) {
  gba_font(FONT_SMALL, FONT_SMALL_GLYPHS, FONT_SMALL_WIDTHS, 13, 13);
  gba_font(FONT_NORMAL, FONT_NORMAL_GLYPHS, FONT_NORMAL_WIDTHS, 15, 16);
  gba_font(FONT_NARROW, FONT_NARROW_GLYPHS, FONT_NARROW_WIDTHS, 15, 16);
}

static struct {
  int state; // 0 not tried, 1 ready, -1 missing
  uint8_t *bg;
  int bg_n;
  uint16_t map[32 * 32];
  uint8_t pal[176 * 2];
  uint8_t slot_main[70], slot_main_nohp[70], slot_wide[54], slot_wide_nohp[54], slot_empty[54];
  uint8_t *ball, *status;
  uint8_t ball_pal[32], status_pal[32], hold[64], hold_pal[32], std_pal[32];
  uint8_t choose[40], use[40], cancel[16];
} A;

static void *lz(uint32_t a, int want) {
  int n = 0;
  uint8_t *p = lz77_rom(a, &n);
  if (p && n < want) free(p), p = NULL;
  return p;
}

static bool load(void) {
  if (A.state) return A.state > 0;
  A.state = -1;
  int n = 0;
  A.bg = lz77_rom(BG_GFX, &n);
  if (!A.bg || n < 32) return false;
  A.bg_n = n / 32;
  uint8_t *m = lz(BG_MAP, sizeof A.map), *p = lz(BG_PAL, sizeof A.pal);
  uint8_t *bp = lz(BALL_PAL, 32), *sp = lz(STATUS_PAL, 32);
  A.ball = lz(BALL_GFX, 32 * 32);
  A.status = lz(STATUS_GFX, 32 * 32);
  bool ok = m && p && bp && sp && A.ball && A.status;
  if (ok) {
    for (int i = 0; i < 32 * 32; i++) A.map[i] = m[i * 2] | m[i * 2 + 1] << 8;
    memcpy(A.pal, p, sizeof A.pal);
    memcpy(A.ball_pal, bp, 32);
    memcpy(A.status_pal, sp, 32);
  }
  free(m), free(p), free(bp), free(sp);
  ok = ok && rom_copy(SLOT_MAIN, A.slot_main, 70) && rom_copy(SLOT_MAIN_NOHP, A.slot_main_nohp, 70) &&
       rom_copy(SLOT_WIDE, A.slot_wide, 54) && rom_copy(SLOT_WIDE_NOHP, A.slot_wide_nohp, 54) &&
       rom_copy(SLOT_WIDE_EMPTY, A.slot_empty, 54) && rom_copy(HOLD_GFX, A.hold, 64) && rom_copy(HOLD_PAL, A.hold_pal, 32) &&
       rom_copy(STD_MENU_PAL, A.std_pal, 32) && rom_copy(TEXT_CHOOSE_MON, A.choose, sizeof A.choose) && rom_copy(TEXT_USE_ON_WHICH, A.use, sizeof A.use) &&
       rom_copy(TEXT_CANCEL, A.cancel, sizeof A.cancel);
  if (!ok) return false;
  A.choose[sizeof A.choose - 1] = A.use[sizeof A.use - 1] = A.cancel[sizeof A.cancel - 1] = 0xFF;
  // sanity: every slot tile must exist, and the strings must end
  for (int i = 0; i < 70; i++)
    if (A.slot_main[i] >= A.bg_n) return false;
  if (!memchr(A.choose, 0xFF, sizeof A.choose) || !memchr(A.cancel, 0xFF, sizeof A.cancel)) return false;
  emerald_fonts();
  A.state = 1;
  return true;
}

bool party_gfx_available(void) { return load(); }
static bool use_msg_;
void party_gfx_use_message(bool on) { use_msg_ = on; }

// ---- layout (PARTY_LAYOUT_SINGLE)
static const uint8_t SPRITE_XY[6][8] = {
    {16, 40, 20, 50, 50, 52, 16, 34},    {104, 18, 108, 28, 136, 27, 102, 25}, {104, 42, 108, 52, 136, 51, 102, 49},
    {104, 66, 108, 76, 136, 75, 102, 73}, {104, 90, 108, 100, 136, 99, 102, 97}, {104, 114, 108, 124, 136, 123, 102, 121}};
static const uint8_t RECT_L[24] = {24, 11, 40, 13, 32, 20, 32, 8, 64, 20, 8, 8, 38, 37, 24, 8, 53, 37, 24, 8, 24, 35, 48, 3};
static const uint8_t RECT_R[24] = {22, 3, 40, 13, 30, 12, 32, 8, 62, 12, 8, 8, 102, 12, 24, 8, 117, 12, 24, 8, 88, 10, 48, 3};
static const uint8_t COL_DEFAULT[3] = {0, 3, 2}, COL_GENDER[3] = {0, 11, 12};

static void put(Gba *g, int bank, const uint8_t *offsets, const uint8_t *ids, int n) {
  for (int i = 0; i < n; i++) gba_load_pal(g, bank * 16 + offsets[i], A.pal + ids[i] * 2, 1);
}

static int scaled(int hp, int max, int w) {
  if (max <= 0) return 0;
  int f = hp * w / max;
  return f == 0 && hp > 0 ? 1 : f;
}
static int hp_level(int hp, int max) { // 0 green (or full), 1 yellow, 2 red, 3 empty
  if (hp >= max) return 0;
  int f = scaled(hp, max, 48);
  return f > 24 ? 0 : f > 9 ? 1 : f > 0 ? 2 : 3;
}
static int ailment(const Mon *m) { // GetMonAilment without Pokerus: 1 PSN, 2 PRZ, 3 SLP, 4 FRZ, 5 BRN, 7 FNT
  if (m->hp == 0) return 7;
  uint32_t s = m->status;
  if (s & 0x88) return 1;
  if (s & 0x40) return 2;
  if (s & 7) return 3;
  if (s & 0x20) return 4;
  if (s & 0x10) return 5;
  return 0;
}
static uint8_t *num(uint8_t *o, int v, int digits, bool right) {
  char b[8];
  int n = 0;
  if (v < 0) v = 0;
  do b[n++] = v % 10, v /= 10;
  while (v && n < digits);
  if (right)
    for (int i = n; i < digits; i++) *o++ = 0x77; // CHAR_SPACER
  while (n) *o++ = 0xA1 + b[--n];
  return o;
}

static uint16_t icon_species(const Mon *m) {
  if (m->egg) return 412;
  if (m->species == 201) { // Unown letter forms
    uint32_t p = m->pid;
    int l = ((p & 0x03000000) >> 18 | (p & 0x030000) >> 12 | (p & 0x0300) >> 6 | (p & 3)) % 28;
    if (l) return 413 + l - 1;
  }
  return m->species;
}
static bool icon(uint16_t sp, int frame, uint8_t *tiles, uint8_t *pal) {
  uint8_t p[4], ip;
  if (!rom_copy(MON_ICONS + sp * 4, p, 4)) return false;
  uint32_t a = p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
  if (!rom_copy(MON_ICON_PAL_IDX + (sp > 412 ? 201 : sp), &ip, 1) || ip > 5) return false;
  uint8_t pp[4];
  if (!rom_copy(MON_ICON_PALS + ip * 8, pp, 4)) return false;
  uint32_t pa = pp[0] | pp[1] << 8 | pp[2] << 16 | (uint32_t)pp[3] << 24;
  return rom_copy(a + frame * 512, tiles, 512) && rom_copy(pa, pal, 32);
}

static void box(Gba *g, const Mon *m, int slot, bool selected) {
  Win w;
  int bank = 3 + slot, tx = slot ? 12 : 1, ty = slot ? 1 + (slot - 1) * 3 : 3, ww = slot ? 18 : 10, wh = slot ? 3 : 7;
  const uint8_t *r = slot ? RECT_R : RECT_L;
  win_init(&w, ww, wh, 0);
  if (!m) {
    for (int y = 0; y < 3; y++)
      for (int x = 0; x < 18; x++) win_tile(&w, A.bg + A.slot_empty[y * 18 + x] * 32, x, y);
    put(g, bank, (const uint8_t[]){1, 11, 12}, (const uint8_t[]){17, 27, 28}, 3);
    gba_window(g, &w, tx, ty, bank);
    return;
  }
  const uint8_t *map = slot ? (m->egg ? A.slot_wide_nohp : A.slot_wide) : (m->egg ? A.slot_main_nohp : A.slot_main);
  for (int y = 0; y < wh; y++)
    for (int x = 0; x < ww; x++) win_tile(&w, A.bg + map[y * ww + x] * 32, x, y);
  win_text(&w, FONT_SMALL, r[0], r[1], COL_DEFAULT, m->nick_raw);
  if (!m->egg) {
    uint8_t s[16], *e;
    int a = ailment(m);
    if (a == 0) {
      s[0] = 0x34; // {LV}
      e = num(s + 1, m->level, 3, false);
      *e = 0xFF;
      win_text(&w, FONT_SMALL, r[4], r[5], COL_DEFAULT, s);
    }
    bool nidoran = (m->species == 29 || m->species == 32);
    if (m->gender < 2 && !(nidoran && !strcmp(m->nick, species_name(m->species)))) {
      put(g, bank, (const uint8_t[]){11, 12}, m->gender ? (const uint8_t[]){75, 76} : (const uint8_t[]){59, 60}, 2);
      s[0] = m->gender ? 0xB6 : 0xB5, s[1] = 0xFF;
      win_text(&w, FONT_SMALL, r[8], r[9], COL_GENDER, s);
    }
    e = num(s, m->hp, 3, true);
    e[0] = 0xBA, e[1] = 0xFF;
    win_text(&w, FONT_SMALL, r[12], r[13], COL_DEFAULT, s);
    s[0] = 0xBA;
    e = num(s + 1, m->maxhp, 3, true);
    *e = 0xFF;
    win_text(&w, FONT_SMALL, r[16], r[17], COL_DEFAULT, s);
    static const uint8_t bar[3][2] = {{57, 58}, {73, 74}, {89, 90}};
    int lv = hp_level(m->hp, m->maxhp);
    put(g, bank, (const uint8_t[]){9, 10}, bar[lv > 2 ? 2 : lv], 2);
    int f = scaled(m->hp, m->maxhp, r[22]);
    win_rect(&w, 10, r[20], r[21], f, 1);
    win_rect(&w, 9, r[20], r[21] + 1, f, 2);
    if (f != r[22]) {
      win_rect(&w, 0x0D, r[20] + f, r[21], r[22] - f, 1);
      win_rect(&w, 0x02, r[20] + f, r[21] + 1, r[22] - f, 2);
    }
  }
  bool fainted = m->hp == 0;
  if (fainted && selected)
    put(g, bank, (const uint8_t[]){4, 5, 6}, (const uint8_t[]){148, 149, 150}, 3);
  else if (fainted)
    put(g, bank, (const uint8_t[]){4, 5, 6}, (const uint8_t[]){84, 85, 86}, 3);
  else if (selected)
    put(g, bank, (const uint8_t[]){4, 5, 6}, (const uint8_t[]){116, 117, 118}, 3);
  else
    put(g, bank, (const uint8_t[]){4, 5, 6}, (const uint8_t[]){52, 53, 54}, 3);
  if (selected)
    put(g, bank, (const uint8_t[]){1, 7, 8}, (const uint8_t[]){97, 103, 104}, 3);
  else if (fainted)
    put(g, bank, (const uint8_t[]){1, 7, 8}, (const uint8_t[]){81, 87, 88}, 3);
  else
    put(g, bank, (const uint8_t[]){1, 7, 8}, (const uint8_t[]){49, 55, 56}, 3);
  gba_window(g, &w, tx, ty, bank);
}

bool party_gfx_render(const Game *G, int selected, unsigned tick, uint32_t *out) {
  if (!load()) return false;
  static Gba g;
  memset(g.pal, 0, sizeof g.pal);
  gba_load_pal(&g, 0, A.pal, 176);
  for (int b = 4; b <= 8; b++) gba_load_pal(&g, b * 16, A.pal + 3 * 32, 16); // PartyPaletteBufferCopy
  gba_load_pal(&g, 15 * 16, A.std_pal, 16);
  // BG1: background; the Cancel button shows its highlight through the tilemap palette
  static uint16_t map[32 * 32];
  memcpy(map, A.map, sizeof map);
  for (int y = 17; y < 19; y++)
    for (int x = 23; x < 30; x++) map[y * 32 + x] = (map[y * 32 + x] & 0x0FFF) | (selected == 6 ? 2 : 1) << 12;
  gba_tilemap(&g, A.bg, A.bg_n, map, true);
  // BG0: one window per slot, then the Cancel label
  int count = G->party_count < 6 ? G->party_count : 6;
  for (int i = 0; i < 6; i++) box(&g, i < count && G->party[i].species ? &G->party[i] : NULL, i, selected == i);
  Win c;
  win_init(&c, 6, 2, 0);
  win_text(&c, FONT_SMALL, (48 - text_width(FONT_SMALL, A.cancel)) / 2 + 3, 1, COL_DEFAULT, A.cancel);
  gba_window(&g, &c, 24, 17, 3);
  // sprites, back to front by subpriority: Poke Balls (8), icons (4), status and held items (0)
  gba_load_pal(&g, 256 + 6 * 16, A.ball_pal, 16);
  gba_load_pal(&g, 256 + 7 * 16, A.status_pal, 16);
  gba_load_pal(&g, 256 + 8 * 16, A.hold_pal, 16);
  for (int i = 0; i < count; i++)
    if (G->party[i].species) gba_sprite(&g, A.ball + (selected == i ? 16 : 0) * 32, 4, 4, SPRITE_XY[i][6] - 16, SPRITE_XY[i][7] - 16, 6);
  gba_sprite(&g, A.ball + (selected == 6 ? 16 : 0) * 32, 4, 4, 198 - 16, 148 - 16, 6);
  for (int i = 0; i < count; i++) {
    const Mon *m = &G->party[i];
    if (!m->species) continue;
    static const int dur[5] = {6, 8, 14, 22, 29};
    int lv = m->egg ? 0 : m->hp >= m->maxhp ? 0 : hp_level(m->hp, m->maxhp) + 1, frame = lv >= 4 ? 0 : (tick / dur[lv]) & 1;
    int x = SPRITE_XY[i][0], y = SPRITE_XY[i][1];
    if (selected == i)
      y += frame ? -3 : 1;
    else if (i == 0)
      y -= 4;
    else
      x -= 4;
    uint8_t t[512], p[32];
    if (icon(icon_species(m), frame, t, p)) {
      gba_load_pal(&g, 256 + (i % 6) * 16, p, 16);
      gba_sprite(&g, t, 4, 4, x - 16, y - 16, i % 6);
    }
  }
  for (int i = 0; i < count; i++) {
    const Mon *m = &G->party[i];
    if (!m->species || m->egg) continue;
    int a = ailment(m);
    if (a) gba_sprite(&g, A.status + (a - 1) * 4 * 32, 4, 1, SPRITE_XY[i][4] - 16, SPRITE_XY[i][5] - 4, 7);
    if (m->item) gba_sprite(&g, A.hold + (m->item >= 121 && m->item <= 132 ? 32 : 0), 1, 1, SPRITE_XY[i][2] - 4, SPRITE_XY[i][3] - 4, 8);
  }
  // BG2: the message box
  gba_frame(&g, WINDOW_FRAMES, G->frame_type, 1, 17, 21, 2, 13);
  Win msg;
  win_init(&msg, 21, 2, 1);
  win_text(&msg, FONT_NORMAL, 0, 1, (const uint8_t[]){1, 2, 3}, use_msg_ ? A.use : A.choose);
  gba_window(&g, &msg, 1, 17, 15);
  gba_rgba(&g, out);
  return true;
}

unsigned party_gfx_anim_key(const Game *G, int selected, unsigned tick) {
  static const int dur[5] = {6, 8, 14, 22, 29};
  unsigned k = 0;
  for (int i = 0; i < G->party_count && i < 6; i++) {
    const Mon *m = &G->party[i];
    if (!m->species) continue;
    int lv = m->egg ? 0 : m->hp >= m->maxhp ? 0 : hp_level(m->hp, m->maxhp) + 1;
    if (lv < 4) k |= ((tick / dur[lv]) & 1) << i;
  }
  return k | (unsigned)(selected + 1) << 8;
}

int party_gfx_hit(int x, int y) {
  if (x >= 8 && x < 88 && y >= 24 && y < 80) return 0;
  for (int i = 1; i < 6; i++)
    if (x >= 96 && x < 240 && y >= 8 + (i - 1) * 24 && y < 32 + (i - 1) * 24) return i;
  if (x >= 184 && x < 240 && y >= 136 && y < 160) return 6;
  return -1;
}
