// frieNDS companion: Pokemon Emerald (US, BPEE) state read through RetroArch network commands.
// Read only: nothing is ever written to game memory.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
  uint16_t species;  // 0 = empty slot
  bool egg;
  char nick[32];     // UTF-8
  uint8_t level;
  uint16_t hp, maxhp;
  uint16_t stats[5]; // atk def spe spa spd
  uint32_t status;
  uint16_t item;
  uint16_t moves[4];
  uint8_t pp[4];
  uint8_t pp_bonuses;
  uint8_t nature;    // personality % 25
  uint8_t ability_num;
  uint32_t exp;
  uint8_t friendship;
  uint8_t types[2];  // battle only (0xFF = unknown)
} Mon;

typedef struct {
  uint16_t id, qty;
} Slot;

enum { POCKET_ITEMS, POCKET_BALLS, POCKET_TMHM, POCKET_BERRIES, POCKET_KEY, POCKET_COUNT };

typedef struct {
  // connection and game state
  int link;          // 0 waiting, 1 ok, -1 no answer, -2 core has no memory map, -3 other game
  char game_code[5];
  bool in_game;      // a save is loaded and the player is in the overworld or a battle
  // trainer
  char name[24];
  uint8_t gender;
  uint16_t tid;
  uint32_t money;
  uint16_t hours;
  uint8_t minutes;
  uint8_t badges;    // bit mask, bit 0 = first badge
  bool has_dex;
  int seen, owned;
  // party
  int party_count;
  Mon party[6];
  // bag
  Slot pocket[POCKET_COUNT][64];
  int pocket_n[POCKET_COUNT];
  // location
  uint8_t mapsec, heal_mapsec;
  int16_t x, y;
  // battle
  bool in_battle;
  int battlers;
  Mon battle[4];     // 0 player left, 1 opponent left, 2 player right, 3 opponent right
  uint32_t serial;   // changes when anything shown changes
} Game;

// RetroArch link (ra.c)
bool ra_open(const char *host, int port);
int ra_read(uint32_t addr, void *buf, int n); // n on success, -1 no answer, -2 no memory map
const uint8_t *rom(uint32_t addr, int n);   // cached ROM bytes, NULL on failure
void ra_close(void);

// game data (emerald.c)
void emerald_poll(Game *g);
const char *species_name(uint16_t sp);
const char *item_name(uint16_t id);
const char *move_name(uint16_t id);
const char *type_name(uint8_t t);
const char *ability_name(uint16_t species, uint8_t num);
const char *nature_name(uint8_t n);
const char *mapsec_name(uint8_t m);
bool mapsec_rect(uint8_t m, int *x, int *y, int *w, int *h);
int move_power(uint16_t id), move_type(uint16_t id), move_pp(uint16_t id);
void species_types(uint16_t sp, uint8_t t[2]);
int effectiveness(uint8_t atk, const uint8_t def[2]); // x10: 0, 5, 10, 20, 40...
uint32_t exp_for_level(uint16_t sp, int level);
const uint32_t *mon_icon(uint16_t sp, bool egg); // 32x32 RGBA (0 = transparent), NULL if unknown
void title_case(char *s);
