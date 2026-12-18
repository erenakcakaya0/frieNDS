// frieNDS companion: Pokemon Emerald (US, BPEE) state read through RetroArch network commands.
// Read only: nothing is ever written to game memory.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
  uint16_t species;  // 0 = empty slot
  bool egg;
  char nick[32];     // UTF-8
  uint8_t nick_raw[11]; // game encoding, 0xFF terminated (party only)
  uint32_t pid;
  uint8_t gender;    // 0 male, 1 female, 2 none (party only)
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
  uint8_t raw; // index in the pocket as stored in the save block
} Slot;

enum { POCKET_ITEMS, POCKET_BALLS, POCKET_TMHM, POCKET_BERRIES, POCKET_KEY, POCKET_COUNT };

typedef struct {
  // connection and game state
  int link;          // 0 waiting, 1 ok, -1 no answer, -2 core has no memory map, -3 other game
  char game_code[5];
  bool in_game;      // a save is loaded and the player is in the overworld or a battle
  // trainer
  char name[24];
  uint8_t name_raw[8]; // the name in the game's own text encoding (0xFF ends)
  uint8_t gender;
  bool game_clear;   // entered the Hall of Fame (the first star on the trainer card)
  uint16_t tid;
  uint32_t money;
  uint16_t hours;
  uint8_t minutes;
  uint8_t badges;    // bit mask, bit 0 = first badge
  uint8_t frame_type; // text window frame chosen in the game's options
  uint32_t sb1, sb2, key; // save block addresses and the encryption key, for actions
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
  int8_t map_cx, map_cy; // the player's cell on the Town Map (cursor coordinates), -1 when unknown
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
int ra_write(uint32_t addr, const void *buf, int n); // n on success, negative on failure (RetroAchievements hardcore refuses)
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

// item use from the panel (actions.c); the only place that writes game memory
enum { USE_OK, USE_NO_EFFECT, USE_BLOCKED, USE_FAILED };
bool item_usable_here(uint16_t item);                // an item the panel knows how to use on a party Pokemon
bool item_has_effect(uint16_t item, const Mon *m);   // would it do anything to this Pokemon now
int use_item(Game *g, int slot, uint16_t item);      // USE_*
bool hardcore_active(void);
extern const int POCKET_OFFSET[POCKET_COUNT];
#define PLAYER_PARTY_ADDR 0x020244EC
#define BAG_OFFSET 0x560
