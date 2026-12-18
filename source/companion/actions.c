// frieNDS companion: optional item use from the panel (Settings > "Use items from the panel").
// This is the only code that writes game memory. It copies what the game itself does for field medicine:
// HP and status live in the unencrypted part of the party Pokemon, and the bag quantity is XORed with the save key.
// It never runs in battle, and never while RetroAchievements hardcore is on (a memory write would end hardcore).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "emerald.h"

const int POCKET_OFFSET[POCKET_COUNT] = {0x000, 0x0F0, 0x130, 0x230, 0x078};

enum { HEAL_NONE = 0, HEAL_FULL = 0xFFFF, HEAL_HALF = 0xFFFE };
enum { CURE_SLP = 7, CURE_PSN = 0x88, CURE_BRN = 0x10, CURE_FRZ = 0x20, CURE_PRZ = 0x40, CURE_ALL = 0xFF };
typedef struct {
  uint16_t item, heal;
  uint8_t cure;
  bool revive;
} Effect;
// Generation 3 values. Herbal medicine is left out on purpose: it also lowers friendship, which lives in the encrypted data.
static const Effect FX[] = {
    {13, 20, 0, false},        {14, 0, CURE_PSN, false},  {15, 0, CURE_BRN, false},  {16, 0, CURE_FRZ, false},
    {17, 0, CURE_SLP, false},  {18, 0, CURE_PRZ, false},  {19, HEAL_FULL, CURE_ALL, false}, {20, HEAL_FULL, 0, false},
    {21, 200, 0, false},       {22, 50, 0, false},        {23, 0, CURE_ALL, false},  {24, HEAL_HALF, 0, true},
    {25, HEAL_FULL, 0, true},  {26, 50, 0, false},        {27, 60, 0, false},        {28, 80, 0, false},
    {29, 100, 0, false},       {38, 0, CURE_ALL, false},  {44, 20, 0, false},        {133, 0, CURE_PRZ, false},
    {134, 0, CURE_SLP, false}, {135, 0, CURE_PSN, false}, {136, 0, CURE_BRN, false}, {137, 0, CURE_FRZ, false},
    {139, 10, 0, false},       {141, 0, CURE_ALL, false}, {142, 30, 0, false},
};

static const Effect *effect(uint16_t item) {
  for (size_t i = 0; i < sizeof FX / sizeof *FX; i++)
    if (FX[i].item == item) return &FX[i];
  return NULL;
}
bool item_usable_here(uint16_t item) { return effect(item) != NULL; }

static bool apply(const Effect *e, uint16_t *hp, uint16_t max, uint32_t *status) {
  bool did = false;
  if (e->revive) {
    if (*hp != 0) return false;
    *hp = e->heal == HEAL_HALF ? max / 2 : max;
    if (!*hp) *hp = 1;
    return true;
  }
  if (*hp == 0) return false; // only revives work on a fainted Pokemon
  if (e->cure && (*status & e->cure)) *status &= ~(uint32_t)e->cure, did = true;
  if (e->heal && *hp < max) {
    uint32_t n = e->heal == HEAL_FULL ? max : *hp + e->heal;
    *hp = n > max ? max : n;
    did = true;
  }
  return did;
}

bool item_has_effect(uint16_t item, const Mon *m) {
  const Effect *e = effect(item);
  if (!e || !m->species || m->egg) return false;
  uint16_t hp = m->hp;
  uint32_t st = m->status;
  return apply(e, &hp, m->maxhp, &st);
}

static bool truthy(const char *file, const char *key, const char *yes) {
  FILE *f = fopen(file, "r");
  if (!f) return false;
  char l[512];
  bool on = false;
  size_t k = strlen(key);
  while (fgets(l, sizeof l, f)) {
    char *p = l;
    while (*p == ' ') p++;
    if (strncmp(p, key, k) || (p[k] != ' ' && p[k] != '=')) continue;
    p += k;
    while (*p == ' ' || *p == '=' || *p == '"') p++;
    on = !strncmp(p, yes, strlen(yes));
  }
  fclose(f);
  return on;
}
bool hardcore_active(void) {
  const char *sys = getenv("FRIENDS_SYSTEM_CFG") ? getenv("FRIENDS_SYSTEM_CFG") : "/storage/.config/system/configs/system.cfg";
  const char *ra = getenv("FRIENDS_RA_CFG") ? getenv("FRIENDS_RA_CFG") : "/storage/.config/retroarch/retroarch.cfg";
  if (truthy(sys, "global.retroachievements.hardcore", "1") && truthy(sys, "global.retroachievements", "1")) return true;
  return truthy(ra, "cheevos_enable", "true") && truthy(ra, "cheevos_hardcore_mode_enable", "true");
}

static uint16_t rd16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

int use_item(Game *g, int slot, uint16_t item) {
  const Effect *e = effect(item);
  if (!e || slot < 0 || slot >= g->party_count || g->in_battle || !g->in_game) return USE_BLOCKED;
  if (hardcore_active()) return USE_BLOCKED;
  // find the item in the bag (medicine sits in Items, berries in Berries)
  int pocket = item >= 133 ? POCKET_BERRIES : POCKET_ITEMS, raw = -1;
  for (int i = 0; i < g->pocket_n[pocket]; i++)
    if (g->pocket[pocket][i].id == item && g->pocket[pocket][i].qty) raw = g->pocket[pocket][i].raw;
  if (raw < 0) return USE_FAILED;
  // read again right before writing: the player may have changed things since the last poll
  uint32_t mon_at = PLAYER_PARTY_ADDR + slot * 100, bag_at = g->sb1 + BAG_OFFSET + POCKET_OFFSET[pocket] + raw * 4;
  uint8_t mon[100], bs[4];
  if (ra_read(mon_at, mon, 100) != 100 || ra_read(bag_at, bs, 4) != 4) return USE_FAILED;
  if (rd32(mon) != g->party[slot].pid || rd16(bs) != item) return USE_FAILED;
  uint16_t qty = rd16(bs + 2) ^ (g->key & 0xFFFF);
  if (!qty) return USE_FAILED;
  uint16_t hp = rd16(mon + 86), max = rd16(mon + 88);
  uint32_t st = rd32(mon + 80);
  if (!apply(e, &hp, max, &st)) return USE_NO_EFFECT;
  uint8_t w[6] = {st, st >> 8, st >> 16, st >> 24};
  if (ra_write(mon_at + 80, w, 4) != 4) return USE_FAILED;
  w[0] = hp, w[1] = hp >> 8;
  if (ra_write(mon_at + 86, w, 2) != 2) return USE_FAILED;
  // one fewer in the bag; an emptied slot is cleared the way the game's RemoveBagItem leaves it
  qty--;
  uint16_t id = qty ? item : 0, enc = qty ^ (g->key & 0xFFFF);
  uint8_t nb[4] = {id, id >> 8, enc, enc >> 8};
  if (ra_write(bag_at, nb, 4) != 4) return USE_FAILED;
  return USE_OK;
}
