// frieNDS companion: the game's own party screen (Pokemon Emerald), drawn from the player's ROM.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "emerald.h"
bool party_gfx_available(void);
// out: 240x160 RGBA; selected: 0-5 a slot, 6 Cancel, -1 none; tick: 60 Hz frame counter for the icon animation
bool party_gfx_render(const Game *g, int selected, unsigned tick, uint32_t *out);
unsigned party_gfx_anim_key(const Game *g, int selected, unsigned tick); // changes when the next frame looks different
int party_gfx_hit(int x, int y);
void party_gfx_use_message(bool on); // "Use on which POKeMON?" instead of "Choose a POKeMON." // GBA screen coordinates -> 0-5 slot, 6 Cancel, -1 nothing

void emerald_fonts(void);
#define WINDOW_FRAMES 0x0851021c // {tiles, palette} x 20
#define STD_MENU_PAL 0x0860f074
// the game's bag (pocket = 0 Items, 1 Poke Balls, 2 TMs & HMs, 3 Berries, 4 Key Items)
bool bag_gfx_render(const Game *g, int pocket, int sel, int scroll, unsigned tick, uint32_t *out);
int bag_gfx_rows(const Game *g, int pocket); // items + CLOSE BAG
int bag_gfx_hit(int x, int y, int *row);    // 0 nothing, 1 list row (row set), 2 previous pocket, 3 next pocket, 10+n pocket n
// the Town Map: cursor = map section under it (-1 follows the player)
bool map_gfx_render(const Game *g, int cur_x, int cur_y, unsigned tick, uint32_t *out);
bool map_gfx_cell(int x, int y, int *cx, int *cy); // GBA screen -> map cursor cell
// the trainer card (front side) as opened from the player's name in the START menu
bool card_gfx_render(const Game *g, uint32_t *out);
