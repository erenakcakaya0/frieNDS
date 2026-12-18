// frieNDS companion: a second-screen panel for Pokemon Emerald on the bottom screen of the RG DS.
// It reads the running game through RetroArch's network commands and never changes it.
//   frieNDS-companion [--host 127.0.0.1] [--port 55355] [--size WxH] [--shot file.ppm]
#include <SDL2/SDL.h>
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <signal.h>
#include <unistd.h>
#include "draw.h"
#include "emerald.h"
static double now(void);

// ---------- texts (same files as the theme: <theme>/lang/<code>.txt, key=value)
static char *lang_, *lang_en_;
static char *slurp(const char *p) {
  FILE *f = fopen(p, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  char *b = malloc(n + 1);
  b[fread(b, 1, n, f)] = 0;
  fclose(f);
  return b;
}
static bool find(const char *b, const char *k, char *out, int cap) {
  int kl = strlen(k);
  for (const char *l = b; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL) {
    if (!strncmp(l, k, kl) && l[kl] == '=') {
      const char *v = l + kl + 1, *e = strchr(v, '\n');
      int n = e ? e - v : (int)strlen(v);
      if (n >= cap) n = cap - 1;
      memcpy(out, v, n);
      out[n] = 0;
      return true;
    }
  }
  return false;
}
static const char *T(const char *k) {
  static struct {
    char *k, *v;
  } c[128];
  static int n;
  for (int i = 0; i < n; i++)
    if (!strcmp(c[i].k, k)) return c[i].v;
  char v[512];
  if (!(lang_ && find(lang_, k, v, sizeof v)) && !(lang_en_ && find(lang_en_, k, v, sizeof v))) return k;
  if (n == 128) return k;
  c[n].k = strdup(k);
  return c[n++].v = strdup(v);
}

// ---------- theme colours (same table as libfrieNDS)
static struct {
  Color accent, accent2, text, dim, line, card, bg0, bg1, inset;
  bool dark;
} th;
static void setting(const char *file, const char *name, const char *def, char *out, int cap) {
  snprintf(out, cap, "%s", def);
  char *b = slurp(file);
  if (!b) return;
  char k[96];
  snprintf(k, sizeof k, "name=\"%s\" value=\"", name);
  char *p = strstr(b, k);
  if (p) {
    p += strlen(k);
    char *e = strchr(p, '"');
    if (e && e - p < cap) memcpy(out, p, e - p), out[e - p] = 0;
  }
  free(b);
}
static void theme_load(const char *theme) {
  static const struct {
    const char *k;
    Color a, b;
  } R[] = {{"turkuaz", 0x0FA3B8FF, 0x0B6E86FF}, {"mavi", 0x2C7BE0FF, 0x1C4FA0FF},    {"mor", 0x7D57D1FF, 0x51369AFF},
           {"pembe", 0xE0518FFF, 0xA8316AFF},   {"kirmizi", 0xD93A3AFF, 0x9A2430FF}, {"turuncu", 0xE57A1FFF, 0xB04E14FF},
           {"yesil", 0x3A9E4FFF, 0x236B3AFF},   {"gri", 0x66707DFF, 0x3F4752FF}};
  char look[32], col[32], es[300];
  snprintf(es, sizeof es, "%s", getenv("FRIENDS_ES_CFG") ? getenv("FRIENDS_ES_CFG") : "/storage/.config/emulationstation/es_settings.cfg");
  setting(es, "subset.gorunum", "acik", look, sizeof look);
  setting(es, "ThemeColorSet", "turkuaz", col, sizeof col);
  th.accent = R[0].a, th.accent2 = R[0].b;
  for (int i = 0; i < 8; i++)
    if (!strcmp(R[i].k, col)) th.accent = R[i].a, th.accent2 = R[i].b;
  th.dark = !strcmp(look, "koyu");
  if (th.dark) {
    th.text = 0xF1F3F5FF, th.dim = 0xA8B0BBFF, th.line = 0x6A727FFF, th.card = 0x454B55FF;
    th.bg0 = 0x2B2F36FF, th.bg1 = 0x202329FF, th.inset = 0x363B43FF;
  } else {
    th.text = 0x2E343CFF, th.dim = 0x6B7480FF, th.line = 0xB4BAC4FF, th.card = 0xFFFFFFFF;
    th.bg0 = 0xF1F3F6FF, th.bg1 = 0xD9DDE3FF, th.inset = 0xE1E5EAFF;
  }
  (void)theme;
}

// ---------- state
enum { V_PARTY, V_BAG, V_MAP, V_TRAINER, V_BATTLE, V_COUNT };
static Game G;
static int view = V_PARTY, prev_view = V_PARTY, detail = -1, pocket = 0;
static float scroll_ = 0;
static bool dirty = true;
static double started_;

#define P(v) ((v) * S)
static const char *TAB_KEY[V_COUNT] = {"cmp_party", "cmp_bag", "cmp_map", "cmp_trainer", "cmp_battle"};

// hit boxes collected while drawing
typedef struct {
  float x, y, w, h;
  int kind, arg;
} Hit;
enum { H_TAB, H_MON, H_POCKET, H_CLOSE };
static Hit hits[64];
static int nhits;
static void hit(float x, float y, float w, float h, int kind, int arg) {
  if (nhits < 64) hits[nhits++] = (Hit){x, y, w, h, kind, arg};
}

static const char *tname(int t) { // our own translated type names; the ROM's 6-letter ones are a fallback
  char k[24];
  snprintf(k, sizeof k, "cmp_type_%d", t);
  const char *v = T(k);
  return strcmp(v, k) ? v : tname(t);
}
static Color hp_color(int hp, int max) {
  if (max <= 0) return th.line;
  if (hp * 2 > max) return 0x3FBF5FFF;
  if (hp * 5 > max) return 0xE8B020FF;
  return 0xE04848FF;
}
static const char *status_key(uint32_t s) {
  if (s & 7) return "cmp_slp";
  if (s & (1 << 3 | 1 << 7)) return "cmp_psn";
  if (s & 1 << 4) return "cmp_brn";
  if (s & 1 << 5) return "cmp_frz";
  if (s & 1 << 6) return "cmp_par";
  return NULL;
}
static Color status_color(uint32_t s) {
  if (s & 7) return 0x8C8C9CFF;
  if (s & (1 << 3 | 1 << 7)) return 0xA050C0FF;
  if (s & 1 << 4) return 0xE0662EFF;
  if (s & 1 << 5) return 0x48A8E0FF;
  return 0xD8B020FF;
}
static void chip(float x, float y, const char *t, Color bg) {
  float w = text_w(13, true, t) / S + 14;
  rrect(P(x), P(y), P(w), P(20), P(10), bg);
  text(P(x + w / 2), P(y + 1), 13, true, 0xFFFFFFFF, t, 1);
}
static void hp_bar(float x, float y, float w, int hp, int max) {
  rrect(P(x), P(y), P(w), P(10), P(5), th.inset);
  if (max > 0 && hp > 0) rrect(P(x), P(y), P(w * hp / max < 10 ? 10 : w * hp / max), P(10), P(5), hp_color(hp, max));
}

// ---------- battery (same source as the menu's status bar)
static int battery(bool *charging) {
  static double at = -100;
  static int level = -1;
  static bool ch;
  if (now() - at > 20) {
    at = now(), level = -1;
    DIR *d = opendir("/sys/class/power_supply");
    struct dirent *e;
    while (d && level < 0 && (e = readdir(d))) {
      char p[300], v[32] = "";
      snprintf(p, sizeof p, "/sys/class/power_supply/%s/type", e->d_name);
      FILE *f = fopen(p, "r");
      if (!f) continue;
      bool bat = fgets(v, sizeof v, f) && !strncmp(v, "Battery", 7);
      fclose(f);
      if (!bat) continue;
      snprintf(p, sizeof p, "/sys/class/power_supply/%s/capacity", e->d_name);
      if ((f = fopen(p, "r"))) level = fgets(v, sizeof v, f) ? atoi(v) : -1, fclose(f);
      snprintf(p, sizeof p, "/sys/class/power_supply/%s/status", e->d_name);
      if ((f = fopen(p, "r"))) ch = fgets(v, sizeof v, f) && (!strncmp(v, "Charging", 8) || !strncmp(v, "Full", 4)), fclose(f);
    }
    if (d) closedir(d);
  }
  *charging = ch;
  return level;
}

// ---------- header and tabs
static void header(void) {
  rect(0, 0, FW, P(44), th.bg1);
  rect(0, P(44), FW, P(1), th.line);
  const char *loc = G.in_game ? mapsec_name(G.mapsec) : "";
  text_fit(P(16), P(10), 20, true, th.text, *loc ? loc : "Pokémon Emerald", P(400), 0);
  float right = 624;
  bool ch;
  int lv = battery(&ch);
  if (lv >= 0) { // small battery: outline, tip, fill
    Color c = !ch && lv <= 15 ? 0xE04848FF : th.text;
    rrect(P(right - 30), P(14), P(28), P(16), P(4), c);
    rrect(P(right - 28), P(16), P(24), P(12), P(3), th.bg1);
    rrect(P(right - 2), P(19), P(3), P(6), P(1), c);
    rrect(P(right - 27), P(17), P(22 * (lv > 100 ? 100 : lv) / 100.f), P(10), P(2), ch ? 0x3FBF5FFF : c);
    char b[16];
    snprintf(b, sizeof b, "%d%%", lv);
    right -= 36 + text(P(right - 36), P(12), 16, true, th.text, b, 2) / S + 14;
  }
  if (G.in_game) {
    char b[64];
    snprintf(b, sizeof b, "%u:%02u", G.hours, G.minutes);
    text(P(right), P(12), 17, false, th.dim, b, 2);
  }
}
static void tabs(void) {
  float y = 412, h = 56;
  rect(0, P(y - 4), FW, FH - P(y - 4), th.bg1);
  rect(0, P(y - 4), FW, P(1), th.line);
  int n = G.in_battle ? 5 : 4;
  float w = (640 - 16 - (n - 1) * 8.f) / n;
  for (int i = 0; i < n; i++) {
    float x = 8 + i * (w + 8);
    bool on = view == i && detail < 0;
    if (on) {
      rrect(P(x), P(y + 4), P(w), P(h - 8), P(24), th.accent2);
      rrect(P(x), P(y + 2), P(w), P(h - 8), P(24), th.accent);
    } else
      card(P(x), P(y + 2), P(w), P(h - 8), P(24), th.card, th.line);
    text_fit(P(x + w / 2), P(y + 13), 18, true, on ? 0xFFFFFFFF : th.text, T(TAB_KEY[i]), P(w - 12), 1);
    hit(P(x), P(y), P(w), P(h), H_TAB, i);
  }
}

static void message(const char *title, const char *body) {
  card(P(40), P(120), P(560), P(200), P(18), th.card, th.line);
  text_fit(P(320), P(150), 24, true, th.text, title, P(520), 1);
  // simple word wrap
  char line[256] = "", w[128];
  float y = 196;
  const char *s = body;
  while (*s) {
    int n = 0;
    while (s[n] && s[n] != ' ') n++;
    snprintf(w, sizeof w, "%.*s", n, s);
    char test[384];
    snprintf(test, sizeof test, "%s%s%s", line, *line ? " " : "", w);
    if (text_w(17, false, test) > P(500) && *line) {
      text(P(320), P(y), 17, false, th.dim, line, 1);
      y += 26;
      snprintf(line, sizeof line, "%s", w);
    } else
      snprintf(line, sizeof line, "%s", test);
    s += n;
    while (*s == ' ') s++;
  }
  if (*line) text(P(320), P(y), 17, false, th.dim, line, 1);
}

// ---------- party
static void mon_icon_at(const Mon *m, float x, float y, float size) {
  rrect(P(x), P(y), P(size), P(size), P(size / 2), th.inset);
  const uint32_t *ic = mon_icon(m->species, m->egg);
  if (ic) image(ic, 32, 32, P(x), P(y - size * .06f), P(size), P(size));
}
static void party_view(void) {
  for (int i = 0; i < 6; i++) {
    float x = 12 + (i % 2) * 312, y = 54 + (i / 2) * 118, w = 304, h = 110;
    const Mon *m = &G.party[i];
    if (i >= G.party_count || !m->species) {
      rrect(P(x), P(y), P(w), P(h), P(16), th.inset);
      continue;
    }
    card(P(x), P(y), P(w), P(h), P(16), th.card, th.line);
    mon_icon_at(m, x + 10, y + 14, 72);
    text_fit(P(x + 92), P(y + 10), 21, true, th.text, m->egg ? T("cmp_egg") : m->nick, P(140), 0);
    if (!m->egg) {
      char b[32];
      snprintf(b, sizeof b, "%s %u", T("cmp_lv"), m->level);
      text(P(x + w - 14), P(y + 13), 17, true, th.accent, b, 2);
      const char *it = item_name(m->item), *sp = species_name(m->species);
      char line[96];
      if (strcmp(m->nick, sp))
        snprintf(line, sizeof line, "%s%s%s", sp, *it ? " · " : "", it);
      else
        snprintf(line, sizeof line, "%s", it);
      text_fit(P(x + 92), P(y + 40), 14, false, th.dim, line, P(196), 0);
      hp_bar(x + 92, y + 70, w - 106, m->hp, m->maxhp);
      snprintf(b, sizeof b, "%u/%u", m->hp, m->maxhp);
      text(P(x + w - 14), P(y + 82), 15, false, th.dim, b, 2);
      const char *sk = m->hp == 0 ? "cmp_fnt" : status_key(m->status);
      if (sk) chip(x + 92, y + 82, T(sk), m->hp == 0 ? 0x707070FF : status_color(m->status));
    }
    hit(P(x), P(y), P(w), P(h), H_MON, i);
  }
}

static void moves_list(const Mon *m, float x, float y, float w, const uint8_t *enemy_types) {
  for (int i = 0; i < 4; i++) {
    float yy = y + i * 46;
    if (!m->moves[i]) {
      rrect(P(x), P(yy), P(w), P(40), P(12), th.inset);
      continue;
    }
    card(P(x), P(yy), P(w), P(40), P(12), th.card, th.line);
    int t = move_type(m->moves[i]);
    text_fit(P(x + 12), P(yy + 9), 17, true, th.text, move_name(m->moves[i]), P(w * .48f), 0);
    char b[48];
    int maxpp = move_pp(m->moves[i]);
    maxpp += maxpp * ((m->pp_bonuses >> (2 * i)) & 3) / 5;
    snprintf(b, sizeof b, "%s %u/%d", T("cmp_pp"), m->pp[i], maxpp);
    text(P(x + w - 12), P(yy + 11), 14, false, m->pp[i] ? th.dim : 0xE04848FF, b, 2);
    float tx = x + w * .52f;
    if (t >= 0) text_fit(P(tx), P(yy + 11), 14, false, th.dim, tname(t), P(w * .2f), 0);
    if (enemy_types && t >= 0 && move_power(m->moves[i]) > 0) {
      int e = effectiveness(t, enemy_types);
      const char *k = e == 0 ? "cmp_x0" : e < 10 ? "cmp_xhalf" : e > 10 ? "cmp_x2" : NULL;
      if (k) chip(x + w * .52f + 64, yy + 10, T(k), e == 0 ? 0x707070FF : e < 10 ? 0xB07030FF : 0x2E9E50FF);
    }
  }
}

static void detail_view(void) {
  const Mon *m = &G.party[detail];
  card(P(12), P(54), P(616), P(346), P(18), th.card, th.line);
  mon_icon_at(m, 28, 70, 112);
  text_fit(P(156), P(70), 26, true, th.text, m->egg ? T("cmp_egg") : m->nick, P(250), 0);
  rrect(P(560), P(66), P(56), P(36), P(18), th.inset);
  text(P(588), P(68), 24, true, th.text, "×", 1);
  hit(P(552), P(58), P(72), P(52), H_CLOSE, 0);
  if (m->egg) return;
  char b[96];
  snprintf(b, sizeof b, "%s · %s %u", species_name(m->species), T("cmp_lv"), m->level);
  text(P(156), P(106), 16, false, th.dim, b, 0);
  snprintf(b, sizeof b, "%s: %s", T("cmp_nature"), nature_name(m->nature));
  text(P(156), P(132), 15, false, th.text, b, 0);
  snprintf(b, sizeof b, "%s: %s", T("cmp_ability"), ability_name(m->species, m->ability_num));
  text(P(156), P(154), 15, false, th.text, b, 0);
  const char *it = item_name(m->item);
  snprintf(b, sizeof b, "%s: %s", T("cmp_item"), *it ? it : T("cmp_none"));
  text_fit(P(156), P(176), 15, false, th.text, b, P(256), 0);
  // stats: two columns of three on the right
  static const char *SK[6] = {"cmp_hp", "cmp_atk", "cmp_def", "cmp_spa", "cmp_spd", "cmp_spe"};
  int sv[6] = {m->maxhp, m->stats[0], m->stats[1], m->stats[3], m->stats[4], m->stats[2]};
  for (int i = 0; i < 6; i++) {
    float x = 424 + (i / 3) * 96, y = 110 + (i % 3) * 30;
    text_fit(P(x), P(y), 13, false, th.dim, T(SK[i]), P(58), 0);
    snprintf(b, sizeof b, "%d", sv[i]);
    text(P(x + 88), P(y - 1), 15, true, th.text, b, 2);
  }
  // experience
  uint32_t lo = exp_for_level(m->species, m->level), hi = exp_for_level(m->species, m->level + 1);
  if (hi > lo && m->level < 100 && m->exp >= lo && m->exp < hi) {
    float f = (float)(m->exp - lo) / (hi - lo);
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    rrect(P(28), P(208), P(584), P(8), P(4), th.inset);
    rrect(P(28), P(208), P(584 * f < 8 ? 8 : 584 * f), P(8), P(4), 0x4AA8E8FF);
    snprintf(b, sizeof b, "%s: %u", T("cmp_next"), hi - m->exp);
    text(P(612), P(186), 13, false, th.dim, b, 2);
  }
  // moves, two columns
  Mon two = *m;
  for (int c = 0; c < 2; c++) {
    memset(two.moves, 0, sizeof two.moves);
    two.moves[0] = m->moves[c * 2], two.moves[1] = m->moves[c * 2 + 1];
    two.pp[0] = m->pp[c * 2], two.pp[1] = m->pp[c * 2 + 1];
    two.pp_bonuses = (m->pp_bonuses >> (4 * c)) & 15;
    for (int i = 0; i < 2; i++) {
      float yy = 230 + i * 46;
      if (!two.moves[i]) continue;
      Mon one = two;
      one.moves[0] = two.moves[i], one.pp[0] = two.pp[i], one.pp_bonuses = (two.pp_bonuses >> (2 * i)) & 3;
      one.moves[1] = one.moves[2] = one.moves[3] = 0;
      // draw just the one row
      float x = 28 + c * 296, w = 288;
      card(P(x), P(yy), P(w), P(40), P(12), th.card, th.line);
      int t = move_type(one.moves[0]);
      text_fit(P(x + 12), P(yy + 9), 17, true, th.text, move_name(one.moves[0]), P(w * .5f), 0);
      int maxpp = move_pp(one.moves[0]);
      maxpp += maxpp * (one.pp_bonuses & 3) / 5;
      snprintf(b, sizeof b, "%u/%d", one.pp[0], maxpp);
      text(P(x + w - 12), P(yy + 11), 14, false, one.pp[0] ? th.dim : 0xE04848FF, b, 2);
      if (t >= 0) text_fit(P(x + w * .56f), P(yy + 11), 14, false, th.dim, tname(t), P(w * .25f), 0);
    }
  }
  snprintf(b, sizeof b, "%s %u", T("cmp_friendship"), m->friendship);
  text(P(28), P(338), 14, false, th.dim, b, 0);
}

// ---------- bag
static const char *POCKET_TXT[POCKET_COUNT] = {"cmp_items", "cmp_balls", "cmp_tms", "cmp_berries", "cmp_key"};
static void bag_view(void) {
  float w = (616 - 4 * 6) / 5.f;
  for (int i = 0; i < POCKET_COUNT; i++) {
    float x = 12 + i * (w + 6);
    bool on = pocket == i;
    rrect(P(x), P(54), P(w), P(34), P(17), on ? th.accent : th.inset);
    text_fit(P(x + w / 2), P(60), 15, true, on ? 0xFFFFFFFF : th.text, T(POCKET_TXT[i]), P(w - 10), 1);
    hit(P(x), P(50), P(w), P(42), H_POCKET, i);
  }
  int n = G.pocket_n[pocket];
  if (!n) {
    text(P(320), P(220), 17, false, th.dim, T("cmp_empty_pocket"), 1);
    return;
  }
  float top = 98, bottom = 402, rowh = 38;
  int rows = (n + 1) / 2;
  float maxs = rows * rowh - (bottom - top);
  if (maxs < 0) maxs = 0;
  if (scroll_ > maxs) scroll_ = maxs;
  if (scroll_ < 0) scroll_ = 0;
  for (int i = 0; i < n; i++) {
    float x = 12 + (i % 2) * 312, y = top + (i / 2) * rowh - scroll_;
    if (y + rowh < top || y > bottom) continue;
    // rows are clipped by hand: only fully or mostly visible rows are drawn
    if (y < top - 8 || y + rowh - 4 > bottom + 8) continue;
    card(P(x), P(y), P(304), P(rowh - 6), P(10), th.card, th.line);
    char q[16];
    snprintf(q, sizeof q, "×%u", G.pocket[pocket][i].qty);
    float qw = pocket == POCKET_KEY ? 0 : text(P(x + 292), P(y + 6), 15, true, th.dim, q, 2) / S;
    text_fit(P(x + 12), P(y + 5), 16, false, th.text, item_name(G.pocket[pocket][i].id), P(270 - qw), 0);
  }
  if (maxs > 0) { // scroll bar
    float th_h = (bottom - top) * (bottom - top) / (rows * rowh);
    rrect(P(632), P(top + (bottom - top - th_h) * scroll_ / maxs), P(4), P(th_h), P(2), th.line);
  }
}

// ---------- map: drawn from the ROM's region map rectangles (no game art)
static void map_view(void) {
  float cell = (400 - 54 - 76) / 15.f; // 28 x 15 grid, leaving room for the place card
  float gw = cell * 28, gh = cell * 15, gx = 320 - gw / 2, gy = 54;
  rrect(P(gx - 6), P(gy), P(gw + 12), P(gh), P(14), th.dark ? 0x23415AFF : 0xBFDDF0FF);
  for (int pass = 0; pass < 2; pass++)
    for (int m = 0; m < 213; m++) {
      int x, y, w, h;
      bool town = m < 0x10, route = m >= 0x10 && m < 0x32;
      if (!(town || route) || !mapsec_rect(m, &x, &y, &w, &h)) continue;
      if ((pass == 0) != route) continue;
      Color c = route ? (th.dark ? 0x6F8F6AFF : 0x9CCB8FFF) : (th.dark ? 0xD8D2C0FF : 0xFFF8E6FF);
      float pad = route ? cell * .22f : cell * .08f;
      rrect(P(gx + x * cell + pad), P(gy + y * cell + pad), P(w * cell - 2 * pad), P(h * cell - 2 * pad),
            P(route ? cell * .2f : cell * .25f), c);
      if (town) rrect(P(gx + x * cell + pad), P(gy + y * cell + pad), P(w * cell - 2 * pad), P(h * cell - 2 * pad), P(cell * .25f), 0x00000018);
    }
  int x, y, w, h;
  if (G.in_game && mapsec_rect(G.mapsec, &x, &y, &w, &h)) {
    float cx = gx + (x + w / 2.f) * cell, cy = gy + (y + h / 2.f) * cell;
    rrect(P(cx - 13), P(cy - 13), P(26), P(26), P(13), 0xFFFFFFFF);
    rrect(P(cx - 9), P(cy - 9), P(18), P(18), P(9), th.accent);
  }
  float ty = gy + gh + 8;
  card(P(12), P(ty), P(616), P(402 - ty), P(14), th.card, th.line);
  text_fit(P(28), P(ty + 8), 20, true, th.text, G.in_game ? mapsec_name(G.mapsec) : "", P(580), 0);
  if (G.in_game && G.heal_mapsec != 0xFF) {
    char b[96];
    snprintf(b, sizeof b, "%s: %s", T("cmp_last_heal"), mapsec_name(G.heal_mapsec));
    text_fit(P(28), P(ty + 38), 15, false, th.dim, b, P(580), 0);
  }
}

// ---------- trainer
static void trainer_view(void) {
  card(P(12), P(54), P(616), P(346), P(18), th.card, th.line);
  text(P(32), P(70), 28, true, G.gender ? 0xE05088FF : 0x3A78D8FF, G.name, 0);
  char b[64];
  snprintf(b, sizeof b, "%s %05u", T("cmp_id"), G.tid);
  text(P(608), P(78), 18, false, th.dim, b, 2);
  struct {
    const char *k;
    char v[32];
  } rows[3];
  rows[0].k = "cmp_money", snprintf(rows[0].v, 32, "¥%u", G.money);
  rows[1].k = "cmp_time", snprintf(rows[1].v, 32, "%u:%02u", G.hours, G.minutes);
  rows[2].k = "cmp_dex";
  if (G.has_dex)
    snprintf(rows[2].v, 32, "%d / %d", G.owned, G.seen);
  else
    snprintf(rows[2].v, 32, "—");
  for (int i = 0; i < 3; i++) {
    float y = 122 + i * 44;
    rect(P(32), P(y + 38), P(576), P(1), th.line);
    text(P(32), P(y + 8), 18, false, th.dim, T(rows[i].k), 0);
    text(P(608), P(y + 6), 21, true, th.text, rows[i].v, 2);
  }
  text(P(32), P(262), 18, false, th.dim, T("cmp_badges"), 0);
  for (int i = 0; i < 8; i++) {
    float x = 40 + i * 72, y = 300;
    bool on = G.badges >> i & 1;
    rrect(P(x), P(y), P(56), P(56), P(28), on ? th.accent2 : th.inset);
    rrect(P(x + 3), P(y + 3), P(50), P(50), P(25), on ? th.accent : th.inset);
    snprintf(b, sizeof b, "%d", i + 1);
    text(P(x + 28), P(y + 14), 22, true, on ? 0xFFFFFFFF : th.line, b, 1);
  }
}

// ---------- battle
static void battle_card(const Mon *m, float x, float y, float w, bool enemy) {
  card(P(x), P(y), P(w), P(84), P(16), th.card, th.line);
  Mon icon = *m;
  mon_icon_at(&icon, x + 8, y + 10, 64);
  text_fit(P(x + 82), P(y + 8), 19, true, th.text, m->nick, P(w - 170), 0);
  char b[48];
  snprintf(b, sizeof b, "%s %u", T("cmp_lv"), m->level);
  text(P(x + w - 12), P(y + 10), 16, true, th.accent, b, 2);
  hp_bar(x + 82, y + 40, w - 96, m->hp, m->maxhp);
  if (enemy)
    snprintf(b, sizeof b, "%d%%", m->maxhp ? (m->hp * 100 + m->maxhp - 1) / m->maxhp : 0);
  else
    snprintf(b, sizeof b, "%u/%u", m->hp, m->maxhp);
  text(P(x + w - 12), P(y + 56), 14, false, th.dim, b, 2);
  float tx = x + 82;
  for (int t = 0; t < 2; t++) {
    if (m->types[t] == 0xFF || (t == 1 && m->types[1] == m->types[0])) continue;
    tx += text(P(tx), P(y + 56), 14, false, th.dim, tname(m->types[t]), 0) / S + 10;
  }
  const char *sk = status_key(m->status);
  if (sk && m->hp) chip(tx, y + 55, T(sk), status_color(m->status));
}
static void battle_view(void) {
  int n = G.battlers >= 4 ? 2 : 1;
  float w = n == 2 ? 304 : 616;
  for (int i = 0; i < n; i++) battle_card(&G.battle[1 + 2 * i], 12 + i * 312, 54, w, true);
  const Mon *me = &G.battle[0];
  const Mon *foe = &G.battle[1];
  card(P(12), P(146), P(616), P(44), P(14), th.card, th.line);
  mon_icon_at(me, 18, 148, 40);
  text_fit(P(66), P(157), 17, true, th.text, me->nick, P(200), 0);
  char b[48];
  snprintf(b, sizeof b, "%s %u", T("cmp_lv"), me->level);
  text(P(300), P(159), 15, true, th.accent, b, 2);
  hp_bar(316, 163, 200, me->hp, me->maxhp);
  snprintf(b, sizeof b, "%u/%u", me->hp, me->maxhp);
  text(P(616), P(158), 15, false, th.dim, b, 2);
  moves_list(me, 12, 200, 616, foe->types);
}

static void draw(void) {
  nhits = 0;
  fb_clear(th.bg0);
  header();
  if (G.link == 0 || (G.link == -1 && now() - started_ < 12))
    message(T("cmp_connecting"), ""); // RetroArch may still be starting
  else if (G.link == -1)
    message(T("cmp_no_answer_t"), T("cmp_no_answer"));
  else if (G.link == -2)
    message(T("cmp_no_map_t"), T("cmp_no_map"));
  else if (G.link == -3)
    message(T("cmp_unsupported_t"), T("cmp_unsupported"));
  else if (!G.in_game)
    message(T("cmp_not_started_t"), T("cmp_not_started"));
  else if (detail >= 0 && view == V_PARTY)
    detail_view();
  else if (view == V_PARTY)
    party_view();
  else if (view == V_BAG)
    bag_view();
  else if (view == V_MAP)
    map_view();
  else if (view == V_TRAINER)
    trainer_view();
  else if (view == V_BATTLE)
    battle_view();
  if (G.link == 1 && G.in_game) tabs();
}

// A tap gives this window the focus; hand it straight back to the game on the top screen
static void refocus_game(void) {
  const char *top = getenv("FRIENDS_TOP");
  if (!top || fork()) return;
  setenv("TOP_OUTPUT", top, 1);
  execl("/bin/sh", "sh", "-c", ". /storage/.config/frieNDS/common.sh; sway_cmd focus output \"$TOP_OUTPUT\"", (char *)NULL);
  _exit(1);
}
static void tap(float x, float y) {
  refocus_game();
  for (int i = nhits - 1; i >= 0; i--) {
    Hit *h = &hits[i];
    if (x < h->x || y < h->y || x > h->x + h->w || y > h->y + h->h) continue;
    if (h->kind == H_TAB) view = h->arg, detail = -1, scroll_ = 0;
    if (h->kind == H_MON) detail = h->arg;
    if (h->kind == H_CLOSE) detail = -1;
    if (h->kind == H_POCKET) pocket = h->arg, scroll_ = 0;
    dirty = true;
    return;
  }
  if (detail >= 0) detail = -1, dirty = true; // a tap outside the buttons closes the detail card
}

static bool retroarch_running(void) {
  DIR *d = opendir("/proc");
  if (!d) return true;
  struct dirent *e;
  bool found = false;
  while (!found && (e = readdir(d))) {
    if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
    char p[300], c[64] = "";
    snprintf(p, sizeof p, "/proc/%s/comm", e->d_name);
    FILE *f = fopen(p, "r");
    if (!f) continue;
    if (fgets(c, sizeof c, f) && !strncmp(c, "retroarch", 9)) found = true;
    fclose(f);
  }
  closedir(d);
  return found;
}

static double now(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec + t.tv_nsec / 1e9;
}

static void save_ppm(const char *path) {
  FILE *f = fopen(path, "wb");
  if (!f) return;
  fprintf(f, "P6\n%d %d\n255\n", FW, FH);
  for (int i = 0; i < FW * FH; i++) {
    unsigned char c[3] = {fb[i] >> 16, fb[i] >> 8, fb[i]};
    fwrite(c, 1, 3, f);
  }
  fclose(f);
}

int main(int argc, char **argv) {
  const char *host = "127.0.0.1", *shot = NULL;
  int port = 55355, W = 0, H = 0, shot_view = -1, shot_detail = -1, shot_pocket = 0;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--host") && i + 1 < argc) host = argv[++i];
    else if (!strcmp(argv[i], "--port") && i + 1 < argc) port = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--size") && i + 1 < argc) sscanf(argv[++i], "%dx%d", &W, &H);
    else if (!strcmp(argv[i], "--shot") && i + 1 < argc) shot = argv[++i]; // render one frame to a PPM file and exit
    else if (!strcmp(argv[i], "--view") && i + 1 < argc) shot_view = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--detail") && i + 1 < argc) shot_detail = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--pocket") && i + 1 < argc) shot_pocket = atoi(argv[++i]);
  }
  const char *theme = getenv("FRIENDS_THEME") ? getenv("FRIENDS_THEME") : "/storage/roms/themes/frieNDS";
  char p1[400], p2[400], code[8] = "en";
  {
    char *sys = slurp("/storage/.config/system/configs/system.cfg"), v[32];
    if (sys && find(sys, "system.language", v, sizeof v) && *v) snprintf(code, sizeof code, "%.2s", v);
    free(sys);
    if (getenv("FRIENDS_LANG")) snprintf(code, sizeof code, "%.2s", getenv("FRIENDS_LANG"));
  }
  snprintf(p1, sizeof p1, "%s/lang/%s.txt", theme, code);
  lang_ = slurp(p1);
  snprintf(p1, sizeof p1, "%s/lang/en.txt", theme);
  lang_en_ = slurp(p1);
  theme_load(theme);
  snprintf(p1, sizeof p1, "%s/fonts/Medium.ttf", theme);
  snprintf(p2, sizeof p2, "%s/fonts/Bold.ttf", theme);
  if (!fonts_load(p1, p2)) {
    fprintf(stderr, "companion: fonts not found in %s/fonts\n", theme);
    return 1;
  }
  if (!ra_open(host, port)) return 1;
  signal(SIGCHLD, SIG_IGN); // focus helpers need no waiting

  if (shot) { // headless screenshot for documentation and tests
    fb_init(W ? W : 640, H ? H : 480);
    for (int i = 0; i < 3; i++) emerald_poll(&G);
    if (shot_view >= 0) view = shot_view;
    detail = shot_detail;
    pocket = shot_pocket;
    draw();
    save_ppm(shot);
    return 0;
  }

  SDL_SetHint("SDL_VIDEO_WAYLAND_WMCLASS", "frieNDS-companion");
  SDL_SetHint("SDL_VIDEO_X11_WMCLASS", "frieNDS-companion");
  SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
  if (SDL_Init(SDL_INIT_VIDEO) < 0) {
    fprintf(stderr, "companion: %s\n", SDL_GetError());
    return 1;
  }
  SDL_Window *win = SDL_CreateWindow("frieNDS companion", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, W ? W : 640,
                                     H ? H : 480, W ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
  if (!win) {
    fprintf(stderr, "companion: %s\n", SDL_GetError());
    return 1;
  }
  SDL_Renderer *ren = SDL_CreateRenderer(win, -1, 0);
  SDL_Texture *tex = NULL;
  int tw = 0, th_ = 0;
  started_ = now();
  double next_poll = 0, next_check = now() + 5;
  int missing = 0;
  float down_x = 0, down_y = 0, last_y = 0;
  bool down = false, dragged = false;
  for (;;) {
    SDL_Event e;
    int ow, oh;
    SDL_GetRendererOutputSize(ren, &ow, &oh);
    if (ow != tw || oh != th_) {
      if (tex) SDL_DestroyTexture(tex);
      tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, ow, oh);
      fb_init(ow, oh);
      tw = ow, th_ = oh, dirty = true;
    }
    if (SDL_WaitEventTimeout(&e, 60)) do {
        float x = -1, y = -1;
        int kind = 0; // 1 down 2 move 3 up
        if (e.type == SDL_QUIT) return 0;
        if (e.type == SDL_FINGERDOWN || e.type == SDL_FINGERMOTION || e.type == SDL_FINGERUP) {
          x = e.tfinger.x * FW, y = e.tfinger.y * FH;
          kind = e.type == SDL_FINGERDOWN ? 1 : e.type == SDL_FINGERMOTION ? 2 : 3;
        } else if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP || (e.type == SDL_MOUSEMOTION && down)) {
          int ww, wh;
          SDL_GetWindowSize(win, &ww, &wh);
          int mx = e.type == SDL_MOUSEMOTION ? e.motion.x : e.button.x, my = e.type == SDL_MOUSEMOTION ? e.motion.y : e.button.y;
          x = mx * (float)FW / ww, y = my * (float)FH / wh;
          kind = e.type == SDL_MOUSEBUTTONDOWN ? 1 : e.type == SDL_MOUSEMOTION ? 2 : 3;
        } else if (e.type == SDL_WINDOWEVENT)
          dirty = true;
        if (kind == 1) down = true, dragged = false, down_x = x, down_y = y, last_y = y;
        if (kind == 2 && down) {
          if (fabsf(y - down_y) > P(10)) dragged = true;
          if (dragged && view == V_BAG) scroll_ -= (y - last_y) / S, dirty = true;
          last_y = y;
        }
        if (kind == 3 && down) {
          down = false;
          if (!dragged && fabsf(x - down_x) < P(14)) tap(x, y);
        }
      } while (SDL_PollEvent(&e));
    double t = now();
    if (t >= next_poll) {
      uint32_t before = G.serial;
      int link = G.link;
      bool battle = G.in_battle;
      emerald_poll(&G);
      if (G.in_battle && !battle) prev_view = view, view = V_BATTLE, detail = -1;
      if (!G.in_battle && battle && view == V_BATTLE) view = prev_view;
      if (!G.in_battle && view == V_BATTLE) view = V_PARTY;
      if (G.serial != before || G.link != link) dirty = true;
      next_poll = t + (G.link == 1 ? 0.3 : 1.0);
    }
    if (t >= next_check && !getenv("FRIENDS_COMPANION_STAY")) {
      missing = retroarch_running() ? 0 : missing + 1;
      if (missing >= 3) break;
      next_check = t + 1;
    }
    if (dirty) {
      draw();
      SDL_UpdateTexture(tex, NULL, fb, FW * 4);
      SDL_RenderClear(ren);
      SDL_RenderCopy(ren, tex, NULL, NULL);
      SDL_RenderPresent(ren);
      dirty = false;
    }
  }
  SDL_Quit();
  return 0;
}
