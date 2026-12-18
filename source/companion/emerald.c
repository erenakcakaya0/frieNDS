// Pokemon Emerald (US, BPEE) memory layout. Addresses come from the pret/pokeemerald decompilation
// (symbols branch); structures from include/global.h, include/pokemon.h and include/battle.h.
// All names, icons and tables are read from the player's own ROM at run time: nothing from the game is shipped.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "charmap.h"
#include "emerald.h"

// RAM
#define SAVEBLOCK1_PTR 0x03005D8C
#define SAVEBLOCK2_PTR 0x03005D90
#define PLAYER_PARTY_COUNT 0x020244E9
#define PLAYER_PARTY 0x020244EC
#define MAIN_FLAGS (0x030022C0 + 0x439) // gMain: bit 1 = inBattle
#define MAP_HEADER 0x02037318
#define BATTLERS_COUNT 0x0202406C
#define BATTLE_MONS 0x02024084
// ROM tables
#define SPECIES_NAMES 0x083185C8 // [412][11]
#define MOVE_NAMES 0x0831977C    // [355][13]
#define ITEMS 0x085839A0         // struct Item [377], 44 bytes, name first
#define REGION_MAP 0x085A147C    // struct RegionMapLocation [213]
#define MAP_GROUPS 0x08486578
#define ABILITY_NAMES 0x0831B6DB // [78][13]
#define TYPE_NAMES 0x0831AE38    // [18][7]
#define SPECIES_INFO 0x083203CC  // [412], 28 bytes
#define EXP_TABLES 0x0831F72C    // u32 [8][101]
#define NATURE_NAMES 0x0861CB50  // const u8 *[25]
#define BATTLE_MOVES 0x0831C898  // [355], 12 bytes
#define TYPE_EFFECTIVENESS 0x0831ACE8
#define TMHM_MOVES 0x08616040 // u16 [58], TM01..HM08 = items 289..346
#define MON_ICONS 0x0857BCA8
#define MON_ICON_PAL_IDX 0x0857C388
#define MON_ICON_PALS 0x0857C540

#define NUM_SPECIES 412
#define SPECIES_EGG 412
#define NUM_MOVES 355
#define NUM_ITEMS 377
#define NUM_MAPSEC 213

static uint16_t u16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static void decode(const uint8_t *s, int n, char *out, int cap) {
  int o = 0;
  for (int i = 0; i < n && s[i] != 0xFF; i++) {
    const char *c = CHARMAP[s[i]];
    if (!c) continue;
    int l = strlen(c);
    if (o + l >= cap) break;
    memcpy(out + o, c, l);
    o += l;
  }
  out[o] = 0;
}

// "POKé BALL" -> "Poké Ball", "HP UP" -> "HP Up"? No: words of 2 letters and words with digits stay as they are.
void title_case(char *s) {
  char *w = s;
  while (*w) {
    while (*w == ' ' || *w == '-' || *w == '.') w++;
    char *e = w;
    bool letters = true;
    int len = 0;
    while (*e && *e != ' ' && *e != '-' && *e != '.') {
      if ((unsigned char)*e < 0x80 && !((*e >= 'A' && *e <= 'Z') || (*e >= 'a' && *e <= 'z'))) letters = false;
      if (((unsigned char)*e & 0xC0) != 0x80) len++;
      e++;
    }
    if (letters && len > 2)
      for (char *c = w + 1; c < e; c++)
        if (*c >= 'A' && *c <= 'Z') *c += 32;
    w = e;
  }
}

// ---- cached names (ROM never changes)
typedef struct {
  char *s[512];
} Names;
static Names species_, items_, moves_, types_, abilities_, natures_, mapsecs_;

static const char *cached(Names *t, int i, uint32_t addr, int len, bool cased) {
  if (i < 0 || i >= 512) return "?";
  if (t->s[i]) return t->s[i];
  const uint8_t *p = rom(addr, len);
  if (!p) return "?";
  char b[64];
  decode(p, len, b, sizeof b);
  if (cased) title_case(b);
  return t->s[i] = strdup(b);
}
const char *species_name(uint16_t sp) {
  if (sp == 0 || sp >= NUM_SPECIES) return "?";
  return cached(&species_, sp, SPECIES_NAMES + sp * 11, 11, true);
}
const char *item_name(uint16_t id) {
  if (id == 0 || id >= NUM_ITEMS) return "";
  if (items_.s[id]) return items_.s[id];
  const char *n = cached(&items_, id, ITEMS + id * 44, 14, true);
  const uint8_t *p = id >= 289 && id <= 346 ? rom(TMHM_MOVES + (id - 289) * 2, 2) : NULL;
  if (p && *move_name(u16(p))) { // "TM09" -> "TM09 Bullet Seed"
    char b[64];
    snprintf(b, sizeof b, "%s %s", n, move_name(u16(p)));
    free(items_.s[id]);
    n = items_.s[id] = strdup(b);
  }
  return n;
}
const char *move_name(uint16_t id) {
  if (id == 0 || id >= NUM_MOVES) return "";
  return cached(&moves_, id, MOVE_NAMES + id * 13, 13, true);
}
const char *type_name(uint8_t t) {
  if (t >= 18) return "";
  return cached(&types_, t, TYPE_NAMES + t * 7, 7, true);
}
const char *ability_name(uint16_t sp, uint8_t num) {
  if (sp == 0 || sp >= NUM_SPECIES) return "";
  const uint8_t *p = rom(SPECIES_INFO + sp * 28 + 0x16, 2);
  if (!p) return "";
  uint8_t a = p[num & 1] ? p[num & 1] : p[0];
  if (a >= 78) return "";
  return cached(&abilities_, a, ABILITY_NAMES + a * 13, 13, true);
}
const char *nature_name(uint8_t n) {
  if (n >= 25) return "";
  if (natures_.s[n]) return natures_.s[n];
  const uint8_t *p = rom(NATURE_NAMES + n * 4, 4);
  if (!p) return "";
  return cached(&natures_, n, u32(p), 12, true);
}
const char *mapsec_name(uint8_t m) {
  if (m >= NUM_MAPSEC) return "";
  if (mapsecs_.s[m]) return mapsecs_.s[m];
  const uint8_t *p = rom(REGION_MAP + m * 8 + 4, 4);
  if (!p) return "";
  return cached(&mapsecs_, m, u32(p), 24, true);
}
bool mapsec_rect(uint8_t m, int *x, int *y, int *w, int *h) {
  if (m >= NUM_MAPSEC) return false;
  const uint8_t *p = rom(REGION_MAP + m * 8, 4);
  if (!p || !p[2] || !p[3]) return false;
  *x = p[0], *y = p[1], *w = p[2], *h = p[3];
  return true;
}
int move_power(uint16_t id) {
  const uint8_t *p = id && id < NUM_MOVES ? rom(BATTLE_MOVES + id * 12, 12) : NULL;
  return p ? p[1] : 0;
}
int move_type(uint16_t id) {
  const uint8_t *p = id && id < NUM_MOVES ? rom(BATTLE_MOVES + id * 12, 12) : NULL;
  return p ? p[2] : -1;
}
int move_pp(uint16_t id) {
  const uint8_t *p = id && id < NUM_MOVES ? rom(BATTLE_MOVES + id * 12, 12) : NULL;
  return p ? p[4] : 0;
}
void species_types(uint16_t sp, uint8_t t[2]) {
  const uint8_t *p = sp && sp < NUM_SPECIES ? rom(SPECIES_INFO + sp * 28 + 6, 2) : NULL;
  t[0] = p ? p[0] : 0xFF;
  t[1] = p ? p[1] : 0xFF;
}
int effectiveness(uint8_t atk, const uint8_t def[2]) {
  static uint8_t table[0x150];
  static int n = -1;
  if (n < 0) {
    const uint8_t *p = rom(TYPE_EFFECTIVENESS, sizeof table);
    if (!p) return 10;
    memcpy(table, p, sizeof table);
    n = sizeof table / 3;
  }
  int m = 10;
  for (int d = 0; d < 2; d++) {
    if (def[d] == 0xFF || (d == 1 && def[1] == def[0])) continue;
    for (int i = 0; i < n; i++) {
      const uint8_t *e = table + i * 3;
      if (e[0] == 0xFF) break;
      if (e[0] == 0xFE) continue; // Foresight separator
      if (e[0] == atk && e[1] == def[d]) m = m * e[2] / 10;
    }
  }
  return m;
}
uint32_t exp_for_level(uint16_t sp, int level) {
  if (level < 1 || level > 100) return 0;
  const uint8_t *g = sp && sp < NUM_SPECIES ? rom(SPECIES_INFO + sp * 28 + 0x13, 1) : NULL;
  if (!g || *g > 5) return 0;
  const uint8_t *p = rom(EXP_TABLES + (*g * 101 + level) * 4, 4);
  return p ? u32(p) : 0;
}

// ---- party icons: 4 bpp 32x32 tiles and a 16-colour palette, both from the ROM
const uint32_t *mon_icon(uint16_t sp, bool egg) {
  static uint32_t *icons[NUM_SPECIES + 1];
  if (egg) sp = SPECIES_EGG;
  if (sp == 0 || sp > SPECIES_EGG) return NULL;
  if (icons[sp]) return icons[sp];
  const uint8_t *p = rom(MON_ICONS + sp * 4, 4);
  if (!p) return NULL;
  uint32_t gfx = u32(p);
  const uint8_t *ip = rom(MON_ICON_PAL_IDX + sp, 1);
  if (!ip || *ip > 5) return NULL;
  const uint8_t *pp = rom(MON_ICON_PALS + *ip * 8, 4);
  if (!pp) return NULL;
  const uint8_t *pal = rom(u32(pp), 32);
  if (!pal) return NULL;
  uint32_t col[16];
  for (int i = 0; i < 16; i++) {
    uint16_t c = u16(pal + i * 2);
    int r = (c & 31) * 255 / 31, g = (c >> 5 & 31) * 255 / 31, b = (c >> 10 & 31) * 255 / 31;
    col[i] = i ? (uint32_t)r << 24 | g << 16 | b << 8 | 0xFF : 0;
  }
  uint8_t px[512];
  for (int part = 0; part < 512; part += 256) {
    const uint8_t *t = rom(gfx + part, 256);
    if (!t) return NULL;
    memcpy(px + part, t, 256);
  }
  uint32_t *o = malloc(32 * 32 * 4);
  for (int tile = 0; tile < 16; tile++)
    for (int y = 0; y < 8; y++)
      for (int x = 0; x < 8; x++) {
        uint8_t b = px[tile * 32 + y * 4 + x / 2];
        int ci = x & 1 ? b >> 4 : b & 15;
        o[((tile / 4) * 8 + y) * 32 + (tile % 4) * 8 + x] = col[ci];
      }
  return icons[sp] = o;
}

// ---- Pokemon structure (100 bytes): 48 encrypted bytes in 4 substructures whose order depends on the personality
static const uint8_t ORDER[24][4] = {
    {0, 1, 2, 3}, {0, 1, 3, 2}, {0, 2, 1, 3}, {0, 3, 1, 2}, {0, 2, 3, 1}, {0, 3, 2, 1}, {1, 0, 2, 3}, {1, 0, 3, 2},
    {2, 0, 1, 3}, {3, 0, 1, 2}, {2, 0, 3, 1}, {3, 0, 2, 1}, {1, 2, 0, 3}, {1, 3, 0, 2}, {2, 1, 0, 3}, {3, 1, 0, 2},
    {2, 3, 0, 1}, {3, 2, 0, 1}, {1, 2, 3, 0}, {1, 3, 2, 0}, {2, 1, 3, 0}, {3, 1, 2, 0}, {2, 3, 1, 0}, {3, 2, 1, 0}};

static bool parse_mon(const uint8_t *m, Mon *o) {
  memset(o, 0, sizeof *o);
  o->types[0] = o->types[1] = 0xFF;
  uint32_t pid = u32(m), otid = u32(m + 4), key = pid ^ otid;
  if (!pid && !otid) return true; // empty slot
  uint8_t d[48];
  for (int i = 0; i < 48; i += 4) {
    uint32_t v = u32(m + 32 + i) ^ key;
    d[i] = v, d[i + 1] = v >> 8, d[i + 2] = v >> 16, d[i + 3] = v >> 24;
  }
  uint16_t sum = 0;
  for (int i = 0; i < 48; i += 2) sum += u16(d + i);
  if (sum != u16(m + 28)) return false; // torn read or bad egg: keep the previous value
  const uint8_t *ord = ORDER[pid % 24];
  const uint8_t *gr = d + ord[0] * 12, *at = d + ord[1] * 12, *mi = d + ord[3] * 12;
  o->species = u16(gr);
  o->item = u16(gr + 2);
  o->exp = u32(gr + 4);
  o->pp_bonuses = gr[8];
  o->friendship = gr[9];
  for (int i = 0; i < 4; i++) o->moves[i] = u16(at + i * 2), o->pp[i] = at[8 + i];
  uint32_t iv = u32(mi + 4);
  o->egg = iv >> 30 & 1 || m[19] & 4;
  o->ability_num = iv >> 31;
  o->nature = pid % 25;
  o->status = u32(m + 80);
  o->level = m[84];
  o->hp = u16(m + 86);
  o->maxhp = u16(m + 88);
  for (int i = 0; i < 5; i++) o->stats[i] = u16(m + 90 + i * 2);
  o->pid = pid;
  memcpy(o->nick_raw, m + 8, 10);
  o->nick_raw[10] = 0xFF;
  {
    const uint8_t *gr = rom(SPECIES_INFO + o->species * 28 + 0x10, 1);
    o->gender = !gr || *gr == 0xFF ? 2 : *gr == 0xFE ? 1 : *gr == 0 ? 0 : *gr > (pid & 0xFF) ? 1 : 0;
  }
  decode(m + 8, 10, o->nick, sizeof o->nick);
  // a nickname that is just the species name in capitals is shown like the species name
  char up[32];
  snprintf(up, sizeof up, "%s", o->nick);
  title_case(up);
  if (!strcasecmp(up, species_name(o->species))) snprintf(o->nick, sizeof o->nick, "%s", species_name(o->species));
  return o->species < NUM_SPECIES + 1;
}

static void parse_battle_mon(const uint8_t *b, Mon *o) {
  memset(o, 0, sizeof *o);
  o->species = u16(b);
  for (int i = 0; i < 5; i++) o->stats[i] = u16(b + 2 + i * 2);
  for (int i = 0; i < 4; i++) o->moves[i] = u16(b + 0x0C + i * 2), o->pp[i] = b[0x24 + i];
  o->types[0] = b[0x21], o->types[1] = b[0x22];
  o->hp = u16(b + 0x28);
  o->level = b[0x2A];
  o->maxhp = u16(b + 0x2C);
  o->item = u16(b + 0x2E);
  o->pp_bonuses = b[0x3B];
  o->status = u32(b + 0x4C);
  decode(b + 0x30, 11, o->nick, sizeof o->nick);
  char up[32];
  snprintf(up, sizeof up, "%s", o->nick);
  title_case(up);
  if (o->species && o->species < NUM_SPECIES && !strcasecmp(up, species_name(o->species)))
    snprintf(o->nick, sizeof o->nick, "%s", species_name(o->species));
}

static uint32_t map_header(int group, int num) {
  const uint8_t *p = group >= 0 && group < 34 ? rom(MAP_GROUPS + group * 4, 4) : NULL;
  if (!p) return 0;
  uint32_t g = u32(p);
  if (g < 0x08000000 || g >= 0x0A000000 || num < 0 || num > 120) return 0;
  if (!(p = rom(g + num * 4, 4))) return 0;
  uint32_t h = u32(p);
  return h >= 0x08000000 && h < 0x0A000000 ? h : 0;
}

// InitMapBasedOnPlayerLocation (region_map.c), without the few special-cased routes
static void map_cell(Game *g, const uint8_t *s1a) {
  uint8_t hd[0x1C];
  g->map_cx = g->map_cy = -1;
  if (ra_read(MAP_HEADER, hd, sizeof hd) != sizeof hd) return;
  uint8_t ms = hd[0x14], type = hd[0x17];
  uint32_t layout = u32(hd);
  int x = (int16_t)u16(s1a), y = (int16_t)u16(s1a + 2), w = 1, h = 1;
  const uint8_t *warp = NULL;
  if (type == 4 || type == 7) { // underground: the place the player would escape to
    if (hd[0x1A] & 2) warp = s1a + 0x24;
    else x = y = 0, layout = 0;
  } else if (type == 9)
    warp = s1a + 0x14;
  else if (type == 8)
    warp = ms != 0x57 ? s1a + 0x24 : s1a + 0x14;
  if (warp) {
    uint32_t wh = map_header((int8_t)warp[0], (int8_t)warp[1]);
    const uint8_t *p = wh ? rom(wh, 0x1C) : NULL;
    if (!p) return;
    layout = u32(p);
    if (type != 8 || ms == 0x57) ms = p[0x14];
    x = (int16_t)u16(warp + 4), y = (int16_t)u16(warp + 6);
  }
  if (layout) {
    const uint8_t *l = rom(layout, 8);
    if (!l) return;
    w = (int)u32(l), h = (int)u32(l + 4);
  }
  if (ms >= NUM_MAPSEC) return;
  const uint8_t *e = rom(REGION_MAP + ms * 8, 4);
  if (!e || !e[2] || !e[3]) return;
  int sx = w / e[2], sy = h / e[3];
  if (sx < 1) sx = 1;
  if (sy < 1) sy = 1;
  x = x < 0 ? 0 : x / sx, y = y < 0 ? 0 : y / sy;
  if (x >= e[2]) x = e[2] - 1;
  if (y >= e[3]) y = e[3] - 1;
  g->map_cx = e[0] + x + 1, g->map_cy = e[1] + y + 2;
}

static uint8_t map_mapsec(int group, int num) {
  const uint8_t *p = group >= 0 && group < 34 ? rom(MAP_GROUPS + group * 4, 4) : NULL;
  if (!p) return 0xFF;
  uint32_t g = u32(p);
  if (g < 0x08000000 || g >= 0x0A000000 || num < 0 || num > 120) return 0xFF;
  if (!(p = rom(g + num * 4, 4))) return 0xFF;
  uint32_t h = u32(p);
  if (h < 0x08000000 || h >= 0x0A000000) return 0xFF;
  p = rom(h + 0x14, 1);
  return p ? *p : 0xFF;
}

static int popcount(const uint8_t *b, int n) {
  int c = 0;
  for (int i = 0; i < n; i++) c += __builtin_popcount(b[i]);
  return c;
}

static uint32_t fnv(const void *d, int n, uint32_t h) {
  const uint8_t *p = d;
  for (int i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
  return h;
}

void emerald_poll(Game *g) {
  uint8_t hdr[16];
  int r;
  if (!g->game_code[0] || g->link <= 0) {
    r = ra_read(0x080000AC, hdr, 4);
    if (r < 0) {
      g->link = r == -2 ? -2 : -1;
      return;
    }
    memcpy(g->game_code, hdr, 4);
    g->game_code[4] = 0;
    if (strcmp(g->game_code, "BPEE")) {
      g->link = -3;
      return;
    }
    // revision byte: only revision 0 exists for the US release
    g->link = 1;
  }
  uint32_t before = g->serial;
  uint8_t ptrs[8];
  if (ra_read(SAVEBLOCK1_PTR, ptrs, 8) != 8) {
    g->link = -1;
    return;
  }
  uint32_t sb1 = u32(ptrs), sb2 = u32(ptrs + 4);
  uint8_t cnt;
  ra_read(PLAYER_PARTY_COUNT, &cnt, 1);
  g->in_game = sb1 >= 0x02000000 && sb1 < 0x02040000 && sb2 >= 0x02000000 && sb2 < 0x02040000 && cnt >= 1 && cnt <= 6;
  if (!g->in_game) {
    g->serial = fnv(&g->in_game, 1, 7);
    return;
  }
  uint32_t h = 2166136261u;
  // trainer (SaveBlock2)
  uint8_t s2[0xB0];
  if (ra_read(sb2, s2, sizeof s2) != sizeof s2) return;
  decode(s2, 8, g->name, sizeof g->name);
  memcpy(g->name_raw, s2, 7), g->name_raw[7] = 0xFF;
  g->gender = s2[8];
  g->tid = u16(s2 + 0x0A);
  g->hours = u16(s2 + 0x0E);
  g->minutes = s2[0x10];
  g->seen = popcount(s2 + 0x18 + 0x44, 49);
  g->owned = popcount(s2 + 0x18 + 0x10, 49);
  uint32_t key = u32(s2 + 0xAC);
  g->frame_type = s2[0x14] >> 3 & 31;
  g->sb1 = sb1, g->sb2 = sb2, g->key = key;
  h = fnv(s2, 0x15, h);
  h = fnv(s2 + 0x18, 0x78, h);
  // SaveBlock1: position, money, bag, badges
  uint8_t s1a[0x30], money[4], bag[0x848 - 0x560], flags[2];
  if (ra_read(sb1, s1a, sizeof s1a) != sizeof s1a || ra_read(sb1 + 0x490, money, 4) != 4 ||
      ra_read(sb1 + 0x560, bag, sizeof bag) != sizeof bag || ra_read(sb1 + 0x1270 + 0x10C, flags, 2) != 2)
    return;
  g->x = (int16_t)u16(s1a);
  g->y = (int16_t)u16(s1a + 2);
  g->money = u32(money) ^ key;
  g->badges = (flags[0] >> 7 | flags[1] << 1) & 0xFF;
  g->game_clear = flags[0] >> 4 & 1; // FLAG_SYS_GAME_CLEAR (0x864)
  uint8_t fl;
  if (ra_read(sb1 + 0x1270 + 0x861 / 8, &fl, 1) == 1) g->has_dex = fl >> (0x861 % 8) & 1;
  static const int cap[POCKET_COUNT] = {30, 16, 64, 46, 30};
  const int *off = POCKET_OFFSET;
  for (int p = 0; p < POCKET_COUNT; p++) {
    g->pocket_n[p] = 0;
    for (int i = 0; i < cap[p]; i++) {
      const uint8_t *s = bag + off[p] + i * 4;
      uint16_t id = u16(s), q = u16(s + 2) ^ (key & 0xFFFF);
      if (!id) continue;
      g->pocket[p][g->pocket_n[p]++] = (Slot){id, q, (uint8_t)i};
    }
  }
  h = fnv(money, 4, h);
  h = fnv(bag, sizeof bag, h);
  h = fnv(flags, 2, h);
  // location: the current map header lives in RAM; the last heal location is resolved through the ROM map table
  uint8_t ms;
  if (ra_read(MAP_HEADER + 0x14, &ms, 1) == 1) g->mapsec = ms;
  g->heal_mapsec = map_mapsec((int8_t)s1a[0x1C], (int8_t)s1a[0x1D]);
  map_cell(g, s1a);
  h = fnv((const uint8_t *)&g->map_cx, 2, h);
  h = fnv(&g->mapsec, 1, h);
  h = fnv(s1a, 4, h);
  // party
  uint8_t party[600];
  if (ra_read(PLAYER_PARTY, party, sizeof party) == sizeof party) {
    Mon tmp[6];
    bool ok = true;
    for (int i = 0; i < cnt; i++) ok &= parse_mon(party + i * 100, &tmp[i]);
    if (ok) {
      memcpy(g->party, tmp, sizeof tmp);
      g->party_count = cnt;
      h = fnv(party, cnt * 100, h);
    } else
      h = before; // try again next time
  }
  // battle
  uint8_t mf, bc;
  g->in_battle = ra_read(MAIN_FLAGS, &mf, 1) == 1 && mf & 2;
  if (g->in_battle && ra_read(BATTLERS_COUNT, &bc, 1) == 1) {
    g->battlers = bc == 4 ? 4 : 2;
    uint8_t bm[0x58 * 4];
    if (ra_read(BATTLE_MONS, bm, 0x58 * g->battlers) == 0x58 * g->battlers) {
      for (int i = 0; i < g->battlers; i++) parse_battle_mon(bm + i * 0x58, &g->battle[i]);
      h = fnv(bm, 0x58 * g->battlers, h);
    }
  }
  h = fnv(&g->in_battle, 1, h);
  g->serial = h;
}
