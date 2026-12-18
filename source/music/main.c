// frieNDS music: a music player in the style of the DSi's sound app, with Soulseek downloads.
//   frieNDS-music                the app: now playing on the top screen, library and buttons on the bottom (touch) screen
//   frieNDS-music --panel        the small see-through panel over a running game (Anbernic key + R3)
//   frieNDS-music --daemon       the player itself (started by the two above; keeps playing in the background if allowed)
//   frieNDS-music --cmd "next"   sends one command to the player and prints its answer
#include <SDL2/SDL.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "../companion/draw.h"
#include "../companion/pad.h"
#include "decode.h"
#include "music.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO_DEPRECATED
#include "../libfrieNDS/stb_image.h"

static double now(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec + t.tv_nsec / 1e9;
}
static const char *dir_(void) { return getenv("FRIENDS_DIR") ? getenv("FRIENDS_DIR") : "/storage/.config/frieNDS"; }
static const char *music_root(void) { return getenv("FRIENDS_MUSIC") ? getenv("FRIENDS_MUSIC") : "/storage/roms/music"; }
const char *music_socket(void) { return getenv("FRIENDS_MUSIC_SOCK") ? getenv("FRIENDS_MUSIC_SOCK") : "/tmp/frieNDS-music.sock"; }
static char self_[600];

// ================================================================ talking to the player
static int connect_unix(const char *path) {
  int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
  struct sockaddr_un a = {.sun_family = AF_UNIX};
  snprintf(a.sun_path, sizeof a.sun_path, "%s", path);
  if (s >= 0 && connect(s, (struct sockaddr *)&a, sizeof a) == 0) return s;
  if (s >= 0) close(s);
  return -1;
}
static void start_daemon(void) {
  pid_t p = fork();
  if (p == 0) {
    setsid();
    int n = open("/dev/null", O_RDWR);
    if (n >= 0) dup2(n, 0), dup2(n, 1);
    char log[400];
    snprintf(log, sizeof log, "%s/frieNDS.log", dir_());
    int l = open(log, O_WRONLY | O_APPEND | O_CREAT, 0644);
    if (l >= 0) dup2(l, 2);
    execl(self_, self_, "--daemon", (char *)NULL);
    _exit(127);
  }
  if (p > 0) waitpid(p, NULL, WNOHANG);
}
bool music_cmd(const char *req, char *out, int cap) {
  int s = connect_unix(music_socket());
  if (s < 0) {
    start_daemon();
    for (int i = 0; i < 40 && s < 0; i++) SDL_Delay(50), s = connect_unix(music_socket());
    if (s < 0) return false;
  }
  size_t n = strlen(req), w = 0;
  while (w < n) {
    ssize_t r = write(s, req + w, n - w);
    if (r <= 0) break;
    w += r;
  }
  shutdown(s, SHUT_WR);
  int k = 0;
  ssize_t r;
  char dump[4096];
  while ((r = read(s, out && k < cap - 1 ? out + k : dump, out && k < cap - 1 ? cap - 1 - k : sizeof dump)) > 0)
    if (out && k < cap - 1) k += r;
  if (out) out[k] = 0;
  close(s);
  return true;
}

// ================================================================ texts and colours (the theme's own files)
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
  for (const char *l = b; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL)
    if (!strncmp(l, k, kl) && (l[kl] == '=' || l[kl] == '\t')) {
      const char *v = l + kl + 1, *e = strchr(v, '\n');
      int n = e ? e - v : (int)strlen(v);
      if (n >= cap) n = cap - 1;
      memcpy(out, v, n);
      out[n] = 0;
      return true;
    }
  return false;
}
static const char *T(const char *k) {
  static struct {
    char *k, *v;
  } c[256];
  static int n;
  for (int i = 0; i < n; i++)
    if (!strcmp(c[i].k, k)) return c[i].v;
  char v[512];
  if (!(lang_ && find(lang_, k, v, sizeof v)) && !(lang_en_ && find(lang_en_, k, v, sizeof v))) return k;
  if (n == 256) return k;
  c[n].k = strdup(k);
  return c[n++].v = strdup(v);
}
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
static void theme_load(void) {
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
  th.dark = !strcmp(look, "koyu") || !strcmp(look, "gece");
  if (!strcmp(look, "gece")) {
    th.text = 0xE6E8EBFF, th.dim = 0x8C939DFF, th.line = 0x4A505AFF, th.card = 0x1E2126FF;
    th.bg0 = 0x141619FF, th.bg1 = 0x0B0C0EFF, th.inset = 0x1A1C20FF;
  } else if (!strcmp(look, "sicak")) {
    th.text = 0x4A3626FF, th.dim = 0x8A735CFF, th.line = 0xCDB894FF, th.card = 0xFFFBF4FF;
    th.bg0 = 0xFAF1E2FF, th.bg1 = 0xEBDCC4FF, th.inset = 0xF1E5D2FF;
  } else if (th.dark) {
    th.text = 0xF1F3F5FF, th.dim = 0xA8B0BBFF, th.line = 0x6A727FFF, th.card = 0x454B55FF;
    th.bg0 = 0x2B2F36FF, th.bg1 = 0x202329FF, th.inset = 0x363B43FF;
  } else {
    th.text = 0x2E343CFF, th.dim = 0x6B7480FF, th.line = 0xB4BAC4FF, th.card = 0xFFFFFFFF;
    th.bg0 = 0xF1F3F6FF, th.bg1 = 0xD9DDE3FF, th.inset = 0xE1E5EAFF;
  }
}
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

// ================================================================ the player's state
static struct {
  char state[8];
  int index, position, count, shuffle, repeat, volume, background, overlay;
  double pos, len, at; // at: when pos was read
  char path[1024], title[160], artist[160], album[160], cover[600], error[160];
  int levels[16];
  bool ok;
} st;
static void status_parse(const char *r) {
  st.ok = r && *r;
  char v[1100];
#define S_(k, f) \
  if (find(r, k, v, sizeof v)) f;
  S_("state", snprintf(st.state, sizeof st.state, "%s", v));
  S_("index", st.index = atoi(v));
  S_("position", st.position = atoi(v));
  S_("count", st.count = atoi(v));
  S_("pos", st.pos = atof(v));
  S_("len", st.len = atof(v));
  S_("shuffle", st.shuffle = atoi(v));
  S_("repeat", st.repeat = atoi(v));
  S_("volume", st.volume = atoi(v));
  S_("background", st.background = atoi(v));
  S_("overlay", st.overlay = atoi(v));
  S_("path", snprintf(st.path, sizeof st.path, "%s", v));
  S_("title", snprintf(st.title, sizeof st.title, "%s", v));
  S_("artist", snprintf(st.artist, sizeof st.artist, "%s", v));
  S_("album", snprintf(st.album, sizeof st.album, "%s", v));
  S_("cover", snprintf(st.cover, sizeof st.cover, "%s", v));
  S_("error", snprintf(st.error, sizeof st.error, "%s", v));
  if (find(r, "levels", v, sizeof v)) {
    char *p = v;
    for (int i = 0; i < 16; i++) st.levels[i] = (int)strtol(p, &p, 10);
  }
  st.at = now();
}
static bool playing(void) { return !strcmp(st.state, "play"); }
static double pos_now(void) {
  double p = st.pos + (playing() ? now() - st.at : 0);
  return st.len > 0 && p > st.len ? st.len : p;
}
static void psend(const char *req) {
  static char r[8192];
  if (music_cmd(req, r, sizeof r)) status_parse(r);
}

// the cover, scaled once into a square
static uint32_t cover_px[256 * 256];
static bool cover_ok;
static char cover_for[600];
static void cover_update(void) {
  if (!strcmp(cover_for, st.cover)) return;
  snprintf(cover_for, sizeof cover_for, "%s", st.cover);
  cover_ok = false;
  if (!*st.cover) return;
  int w, h, n;
  unsigned char *img = stbi_load(st.cover, &w, &h, &n, 4);
  if (!img) return;
  int side = w < h ? w : h, ox = (w - side) / 2, oy = (h - side) / 2; // centre square
  uint32_t *src = malloc(side * side * 4);
  for (int y = 0; y < side; y++)
    for (int x = 0; x < side; x++) {
      const unsigned char *p = img + ((y + oy) * w + x + ox) * 4;
      src[y * side + x] = (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
    }
  stbi_image_free(img);
  // draw it into a 256x256 frame buffer of our own
  uint32_t *save_fb = fb;
  int sw = FW, sh = FH;
  float ss = S;
  fb = calloc(256 * 256, 4), FW = FH = 256, S = 1;
  clip_reset();
  image_smooth(src, side, side, 0, 0, 256, 256, 0);
  for (int i = 0; i < 256 * 256; i++) { // back to 0xRRGGBBAA
    uint32_t c = fb[i];
    cover_px[i] = (c >> 16 & 255) << 24 | (c >> 8 & 255) << 16 | (c & 255) << 8 | 255;
  }
  free(fb), free(src);
  fb = save_fb, FW = sw, FH = sh, S = ss;
  cover_ok = true;
}

// ================================================================ layout helpers
static float ox; // x offset of the screen being drawn (layout units): 0 top screen, 640 bottom screen
#define X(v) (((v) + ox) * S)
#define Y(v) ((v) * S)
static bool panel_mode, dual;
typedef struct {
  float x, y, w, h;
  int kind, arg;
} Hit;
enum { H_TAB, H_ROW, H_PLAY, H_PREV, H_NEXT, H_SHUFFLE, H_REPEAT, H_SEEK, H_BACK, H_KEY, H_FIELD, H_TOGGLE, H_SEARCH, H_DLS, H_CLOSE, H_ACCOUNT, H_UP };
static Hit hits[160];
static int nhits;
static void hit(float x, float y, float w, float h, int kind, int arg) {
  if (nhits < 160) hits[nhits++] = (Hit){X(x), Y(y), w * S, h * S, kind, arg};
}
static void fmt_time(double s, char *o, int cap) {
  if (s < 0) s = 0;
  int t = (int)s;
  snprintf(o, cap, "%d:%02d", t / 60, t % 60);
}

// icons, drawn (no picture files)
static void icon_play(float cx, float cy, float r, Color c) { tri(X(cx - r * .55f), Y(cy - r * .8f), X(cx - r * .55f), Y(cy + r * .8f), X(cx + r * .85f), Y(cy), c); }
static void icon_pause(float cx, float cy, float r, Color c) {
  rrect(X(cx - r * .62f), Y(cy - r * .75f), r * .44f * S, r * 1.5f * S, r * .12f * S, c);
  rrect(X(cx + r * .18f), Y(cy - r * .75f), r * .44f * S, r * 1.5f * S, r * .12f * S, c);
}
static void icon_skip(float cx, float cy, float r, Color c, bool next) {
  float d = next ? 1 : -1;
  tri(X(cx - d * r * .7f), Y(cy - r * .6f), X(cx - d * r * .7f), Y(cy + r * .6f), X(cx + d * r * .25f), Y(cy), c);
  rrect(X(next ? cx + r * .3f : cx - r * .55f), Y(cy - r * .6f), r * .25f * S, r * 1.2f * S, r * .08f * S, c);
}
static void icon_shuffle(float cx, float cy, float r, Color c) {
  float w = r * .22f;
  line(X(cx - r * .8f), Y(cy + r * .5f), X(cx + r * .5f), Y(cy - r * .5f), w * S, c);
  line(X(cx - r * .8f), Y(cy - r * .5f), X(cx + r * .5f), Y(cy + r * .5f), w * S, c);
  tri(X(cx + r * .45f), Y(cy - r * .85f), X(cx + r * .45f), Y(cy - r * .15f), X(cx + r * .95f), Y(cy - r * .5f), c);
  tri(X(cx + r * .45f), Y(cy + r * .15f), X(cx + r * .45f), Y(cy + r * .85f), X(cx + r * .95f), Y(cy + r * .5f), c);
}
static void icon_repeat(float cx, float cy, float r, Color c, bool one) {
  float w = r * .2f;
  line(X(cx - r * .7f), Y(cy - r * .45f), X(cx + r * .45f), Y(cy - r * .45f), w * S, c);
  line(X(cx + r * .7f), Y(cy + r * .45f), X(cx - r * .45f), Y(cy + r * .45f), w * S, c);
  line(X(cx - r * .7f), Y(cy - r * .45f), X(cx - r * .7f), Y(cy + r * .1f), w * S, c);
  line(X(cx + r * .7f), Y(cy + r * .45f), X(cx + r * .7f), Y(cy - r * .1f), w * S, c);
  tri(X(cx + r * .35f), Y(cy - r * .8f), X(cx + r * .35f), Y(cy - r * .1f), X(cx + r * .85f), Y(cy - r * .45f), c);
  tri(X(cx - r * .35f), Y(cy + r * .1f), X(cx - r * .35f), Y(cy + r * .8f), X(cx - r * .85f), Y(cy + r * .45f), c);
  if (one) text(X(cx), Y(cy - r * .42f), r * .62f, true, c, "1", 1);
}
static void icon_note(float cx, float cy, float r, Color c) {
  line(X(cx - r * .2f), Y(cy + r * .5f), X(cx - r * .2f), Y(cy - r * .7f), r * .16f * S, c);
  line(X(cx - r * .2f), Y(cy - r * .7f), X(cx + r * .55f), Y(cy - r * .9f), r * .16f * S, c);
  line(X(cx + r * .55f), Y(cy - r * .9f), X(cx + r * .55f), Y(cy + r * .3f), r * .16f * S, c);
  rrect(X(cx - r * .62f), Y(cy + r * .3f), r * .5f * S, r * .4f * S, r * .2f * S, c);
  rrect(X(cx + r * .13f), Y(cy + r * .1f), r * .5f * S, r * .4f * S, r * .2f * S, c);
}
static void icon_folder(float x, float y, float s, Color c) {
  rrect(X(x), Y(y + s * .12f), s * .45f * S, s * .2f * S, s * .06f * S, c);
  rrect(X(x), Y(y + s * .22f), s * S, s * .66f * S, s * .1f * S, c);
}
static void icon_down(float cx, float cy, float r, Color c) { // download arrow
  line(X(cx), Y(cy - r * .8f), X(cx), Y(cy + r * .2f), r * .22f * S, c);
  tri(X(cx - r * .55f), Y(cy - r * .05f), X(cx + r * .55f), Y(cy - r * .05f), X(cx), Y(cy + r * .55f), c);
  line(X(cx - r * .7f), Y(cy + r * .85f), X(cx + r * .7f), Y(cy + r * .85f), r * .2f * S, c);
}
static void icon_search(float cx, float cy, float r, Color c) {
  rrect(X(cx - r * .75f), Y(cy - r * .75f), r * 1.1f * S, r * 1.1f * S, r * .55f * S, c);
  rrect(X(cx - r * .55f), Y(cy - r * .55f), r * .7f * S, r * .7f * S, r * .35f * S, th.card);
  line(X(cx + r * .2f), Y(cy + r * .2f), X(cx + r * .75f), Y(cy + r * .75f), r * .25f * S, c);
}
static void icon_gear(float cx, float cy, float r, Color c, Color hole) {
  for (int i = 0; i < 8; i++) {
    float a = i * (float)M_PI / 4;
    line(X(cx + cosf(a) * r * .45f), Y(cy + sinf(a) * r * .45f), X(cx + cosf(a) * r * .85f), Y(cy + sinf(a) * r * .85f), r * .3f * S, c);
  }
  rrect(X(cx - r * .62f), Y(cy - r * .62f), r * 1.24f * S, r * 1.24f * S, r * .62f * S, c);
  rrect(X(cx - r * .25f), Y(cy - r * .25f), r * .5f * S, r * .5f * S, r * .25f * S, hole);
}
static void toggle_sw(float x, float y, bool on) { // a DSi-like switch
  rrect(X(x), Y(y), 64 * S, 34 * S, 17 * S, on ? th.accent : th.inset);
  rrect(X(x + (on ? 32 : 2)), Y(y + 2), 30 * S, 30 * S, 15 * S, 0xFFFFFFFF);
}
static void status_bar(void) { // clock and battery, top right of the top screen
  char b[32];
  time_t t = time(NULL);
  struct tm *lt = localtime(&t);
  bool ch;
  int lv = battery(&ch);
  float right = 624;
  if (lv >= 0) {
    Color c = !ch && lv <= 15 ? 0xE04848FF : th.text;
    rrect(X(right - 30), Y(14), 28 * S, 16 * S, 4 * S, c);
    rrect(X(right - 28), Y(16), 24 * S, 12 * S, 3 * S, th.bg1);
    rrect(X(right - 2), Y(19), 3 * S, 6 * S, 1 * S, c);
    rrect(X(right - 27), Y(17), 22 * (lv > 100 ? 100 : lv) / 100.f * S, 10 * S, 2 * S, ch ? 0x3FBF5FFF : c);
    right -= 44;
  }
  snprintf(b, sizeof b, "%d:%02d", lt->tm_hour, lt->tm_min);
  text(X(right), Y(12), 17, true, th.text, b, 2);
}

// ================================================================ library (the music folder)
typedef struct {
  char name[256];
  bool dir;
} Entry;
static Entry *ents;
static int nents, lib_sel;
static float lib_scroll;
static char cwd[1024];
static int cmp_ent(const void *a, const void *b) {
  const Entry *x = a, *y = b;
  if (x->dir != y->dir) return x->dir ? -1 : 1;
  return strcasecmp(x->name, y->name);
}
static void lib_load(const char *dir) {
  snprintf(cwd, sizeof cwd, "%s", dir);
  free(ents), ents = NULL, nents = 0, lib_sel = 0, lib_scroll = 0;
  DIR *d = opendir(dir);
  if (!d) return;
  int cap = 0;
  struct dirent *e;
  while ((e = readdir(d))) {
    if (e->d_name[0] == '.') continue;
    char p[1400];
    snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
    struct stat s;
    if (stat(p, &s)) continue;
    bool isdir = S_ISDIR(s.st_mode);
    if (!isdir && !dec_supported(e->d_name)) continue;
    if (strstr(e->d_name, ".part")) continue;
    if (nents == cap) ents = realloc(ents, (cap = cap ? cap * 2 : 64) * sizeof *ents);
    snprintf(ents[nents].name, sizeof ents[nents].name, "%s", e->d_name);
    ents[nents++].dir = isdir;
  }
  closedir(d);
  qsort(ents, nents, sizeof *ents, cmp_ent);
}
static void display_name(const char *file, char *o, int cap) { // "03 - Song.mp3" -> "Song"
  snprintf(o, cap, "%s", file);
  char *d = strrchr(o, '.');
  if (d && d != o) *d = 0;
}
static void play_folder_from(int k) {
  static char req[1 << 20];
  int n = snprintf(req, sizeof req, "set %d\n", 0), idx = 0, first = 0;
  for (int i = 0; i < nents; i++) {
    if (ents[i].dir) continue;
    if (i == k) first = idx;
    n += snprintf(req + n, sizeof req - n, "%s/%s\n", cwd, ents[i].name);
    idx++;
    if (n > (int)sizeof req - 2000) break;
  }
  if (!idx) return;
  char head[32];
  int hl = snprintf(head, sizeof head, "set %d", first);
  // replace the first line
  char *nl = strchr(req, '\n');
  memmove(req + hl, nl, strlen(nl) + 1);
  memcpy(req, head, hl);
  psend(req);
}

// ================================================================ queue (what plays next)
static char **qnames;
static int nq, q_sel;
static float q_scroll;
static int q_for = -1;
static void queue_load(void) {
  static char buf[1 << 20];
  for (int i = 0; i < nq; i++) free(qnames[i]);
  free(qnames), qnames = NULL, nq = 0;
  if (!music_cmd("queue", buf, sizeof buf)) return;
  int cap = 0;
  for (char *l = buf; *l;) {
    char *e = strchr(l, '\n');
    if (e) *e = 0;
    if (*l) {
      if (nq == cap) qnames = realloc(qnames, (cap = cap ? cap * 2 : 64) * sizeof *qnames);
      qnames[nq++] = strdup(l);
    }
    if (!e) break;
    l = e + 1;
  }
  q_for = st.count;
}

// ================================================================ Soulseek (slsk.py keeps the connection and downloads)
static const char *slsk_dir(void) { return getenv("FRIENDS_SLSK_DIR") ? getenv("FRIENDS_SLSK_DIR") : "/tmp/frieNDS-slsk"; }
typedef struct {
  char user[64], path[512], name[256];
  long long size;
  int bitrate, duration, slot, queue, speed;
} Result;
typedef struct {
  char user[64], name[256], state[24], info[96];
  long long size, done;
  int id;
} Download;
static Result *res;
static int nres, res_sel, dl_sel;
static float res_scroll, dl_scroll;
static Download *dls;
static int ndls;
static char sk_state[32], sk_user[64], sk_msg[160], sk_query[160];
static bool sk_dls; // the downloads list instead of the results
static double sk_read_at;
static long long res_mtime, dl_mtime;
static bool slsk_send(const char *line) {
  char p[300];
  snprintf(p, sizeof p, "%s/slsk.sock", slsk_dir());
  int s = connect_unix(p);
  if (s < 0) { // start it
    pid_t c = fork();
    if (c == 0) {
      setsid();
      int n = open("/dev/null", O_RDWR);
      if (n >= 0) dup2(n, 0), dup2(n, 1), dup2(n, 2);
      char py[400];
      snprintf(py, sizeof py, "%s/slsk.py", getenv("FRIENDS_SLSK_PY") ? getenv("FRIENDS_SLSK_PY") : dir_());
      execlp("python3", "python3", "-I", py, "serve", (char *)NULL);
      _exit(127);
    }
    for (int i = 0; i < 60 && s < 0; i++) SDL_Delay(50), s = connect_unix(p);
    if (s < 0) return false;
  }
  bool ok = write(s, line, strlen(line)) == (ssize_t)strlen(line) && write(s, "\n", 1) == 1;
  char b[64];
  shutdown(s, SHUT_WR);
  while (read(s, b, sizeof b) > 0) {
  }
  close(s);
  return ok;
}
static char *field(char **p) { // next tab-separated field
  char *s = *p, *t = strchr(s, '\t');
  if (t) *t = 0, *p = t + 1;
  else *p = s + strlen(s);
  return s;
}
static void slsk_read(void) {
  char p[300];
  sk_read_at = now();
  snprintf(p, sizeof p, "%s/status.tsv", slsk_dir());
  char *b = slurp(p);
  *sk_state = *sk_msg = 0;
  if (b) {
    find(b, "state", sk_state, sizeof sk_state);
    find(b, "user", sk_user, sizeof sk_user);
    find(b, "message", sk_msg, sizeof sk_msg);
    free(b);
  } else { // never started: the account file tells whether one is set up
    snprintf(p, sizeof p, "%s/soulseek.ini", dir_());
    b = slurp(p);
    *sk_user = 0;
    if (b) find(b, "user", sk_user, sizeof sk_user), free(b);
  }
  struct stat s;
  snprintf(p, sizeof p, "%s/results.tsv", slsk_dir());
  if (!stat(p, &s) && s.st_mtime * 1000LL + s.st_mtim.tv_nsec / 1000000 != res_mtime && (b = slurp(p))) {
    res_mtime = s.st_mtime * 1000LL + s.st_mtim.tv_nsec / 1000000;
    free(res), res = NULL, nres = 0;
    int cap = 0;
    for (char *l = b; *l;) {
      char *e = strchr(l, '\n');
      if (e) *e = 0;
      char *q = l;
      if (*l) {
        if (nres == cap) res = realloc(res, (cap = cap ? cap * 2 : 64) * sizeof *res);
        Result *r = &res[nres];
        snprintf(r->user, sizeof r->user, "%s", field(&q));
        snprintf(r->path, sizeof r->path, "%s", field(&q));
        r->size = atoll(field(&q)), r->bitrate = atoi(field(&q)), r->duration = atoi(field(&q));
        r->slot = atoi(field(&q)), r->queue = atoi(field(&q)), r->speed = atoi(field(&q));
        const char *bs = strrchr(r->path, '\\');
        snprintf(r->name, sizeof r->name, "%s", bs ? bs + 1 : r->path);
        nres++;
      }
      if (!e) break;
      l = e + 1;
    }
    free(b);
    if (res_sel >= nres) res_sel = nres ? nres - 1 : 0;
  }
  snprintf(p, sizeof p, "%s/downloads.tsv", slsk_dir());
  if (!stat(p, &s) && s.st_mtime * 1000LL + s.st_mtim.tv_nsec / 1000000 != dl_mtime && (b = slurp(p))) {
    dl_mtime = s.st_mtime * 1000LL + s.st_mtim.tv_nsec / 1000000;
    free(dls), dls = NULL, ndls = 0;
    int cap = 0;
    for (char *l = b; *l;) {
      char *e = strchr(l, '\n');
      if (e) *e = 0;
      char *q = l;
      if (*l) {
        if (ndls == cap) dls = realloc(dls, (cap = cap ? cap * 2 : 32) * sizeof *dls);
        Download *d = &dls[ndls];
        d->id = atoi(field(&q));
        snprintf(d->user, sizeof d->user, "%s", field(&q));
        const char *path = field(&q), *bs = strrchr(path, '\\');
        snprintf(d->name, sizeof d->name, "%s", bs ? bs + 1 : path);
        d->size = atoll(field(&q)), d->done = atoll(field(&q));
        snprintf(d->state, sizeof d->state, "%s", field(&q));
        snprintf(d->info, sizeof d->info, "%s", field(&q));
        ndls++;
      }
      if (!e) break;
      l = e + 1;
    }
    free(b);
  }
}

// ================================================================ on-screen keyboard (bottom screen)
static struct {
  bool open, secret, shift;
  int purpose; // 1 search, 2 user name, 3 password
  char text[160];
  int sel; // focused key
} kb;
static const char *KB_ROWS[2][4] = {{"1234567890", "qwertyuiop", "asdfghjkl'", "zxcvbnm-.&"},
                                    {"!@#$%^*()_", "QWERTYUIOP", "ASDFGHJKL\"", "ZXCVBNM,?/"}};
enum { KB_KEYS = 40, KB_SHIFT = 40, KB_SPACE, KB_DEL, KB_CANCEL, KB_OK, KB_N };
static char kb_user[64];
static void kb_open(int purpose, const char *init, bool secret) {
  kb.open = true, kb.purpose = purpose, kb.secret = secret, kb.shift = false, kb.sel = 11;
  snprintf(kb.text, sizeof kb.text, "%s", init ? init : "");
}
static void kb_key_rect(int k, float *x, float *y, float *w, float *h) {
  float top = 150, kw = 60, kh = 52;
  if (k < KB_KEYS) *x = 20 + (k % 10) * kw, *y = top + (k / 10) * kh, *w = kw - 6, *h = kh - 6;
  else {
    static const float bx[] = {20, 140, 380, 470, 530}, bw[] = {114, 234, 84, 54, 90};
    *x = bx[k - KB_KEYS], *y = top + 4 * kh, *w = bw[k - KB_KEYS], *h = kh - 6;
  }
}
static void kb_draw(void) {
  rect(X(0), Y(0), 640 * S, 480 * S, th.bg0);
  const char *title = kb.purpose == 1 ? T("mus_search_title") : kb.purpose == 2 ? T("mus_sk_user") : T("mus_sk_pass");
  text_fit(X(24), Y(18), 22, true, th.text, title, 590 * S, 0);
  card(X(20), Y(62), 600 * S, 64 * S, 16 * S, th.card, th.accent);
  char shown[200];
  if (kb.secret) {
    int n = strlen(kb.text);
    for (int i = 0; i < n && i < 60; i++) shown[i] = '*';
    shown[n < 60 ? n : 60] = 0;
  } else
    snprintf(shown, sizeof shown, "%s", kb.text);
  float w = text_w(24, false, shown);
  float tx = 36 * S + ox * S;
  if (w > 560 * S) tx -= w - 560 * S;
  clip(X(32), Y(64), 576 * S, 60 * S);
  text(tx, Y(78), 24, false, th.text, shown, 0);
  if (fmod(now(), 1) < .6) rect(tx + w + 2 * S, Y(76), 2 * S, 32 * S, th.accent);
  clip_reset();
  for (int k = 0; k < KB_N; k++) {
    float x, y, ww, hh;
    kb_key_rect(k, &x, &y, &ww, &hh);
    bool f = kb.sel == k, special = k >= KB_KEYS;
    Color fill = k == KB_OK ? th.accent : f ? th.accent2 : special ? th.inset : th.card;
    card(X(x), Y(y), ww * S, hh * S, 10 * S, fill, f ? th.accent : th.line);
    Color tc = k == KB_OK || f ? 0xFFFFFFFF : th.text;
    char lbl[8];
    if (k < KB_KEYS) snprintf(lbl, sizeof lbl, "%c", KB_ROWS[kb.shift][k / 10][k % 10]);
    const char *l = k < KB_KEYS ? lbl : k == KB_SHIFT ? (kb.shift ? "abc" : "ABC") : k == KB_SPACE ? T("mus_space") : k == KB_DEL ? "⌫" : k == KB_CANCEL ? "×" : T("mus_ok");
    if (k == KB_DEL) { // a drawn backspace
      float cx = x + ww / 2, cy = y + hh / 2;
      tri(X(cx - 18), Y(cy), X(cx - 8), Y(cy - 10), X(cx - 8), Y(cy + 10), tc);
      rrect(X(cx - 9), Y(cy - 10), 26 * S, 20 * S, 3 * S, tc);
      line(X(cx - 1), Y(cy - 5), X(cx + 9), Y(cy + 5), 2.5f * S, fill);
      line(X(cx + 9), Y(cy - 5), X(cx - 1), Y(cy + 5), 2.5f * S, fill);
    } else
      text_fit(X(x + ww / 2), Y(y + hh / 2 - 13), 21, true, tc, l, (ww - 8) * S, 1);
    hit(x, y, ww, hh, H_KEY, k);
  }
}
static void kb_finish(bool ok);
static void kb_press(int k) {
  int n = strlen(kb.text);
  if (k < KB_KEYS && n < (int)sizeof kb.text - 2) kb.text[n] = KB_ROWS[kb.shift][k / 10][k % 10], kb.text[n + 1] = 0;
  else if (k == KB_SHIFT) kb.shift = !kb.shift;
  else if (k == KB_SPACE && n < (int)sizeof kb.text - 2) kb.text[n] = ' ', kb.text[n + 1] = 0;
  else if (k == KB_DEL && n) {
    while (n > 0 && ((unsigned char)kb.text[n - 1] & 0xC0) == 0x80) n--;
    kb.text[n > 0 ? n - 1 : 0] = 0;
  } else if (k == KB_CANCEL) kb_finish(false);
  else if (k == KB_OK) kb_finish(true);
}
static void kb_move(int dx, int dy) {
  float x, y, w, h;
  kb_key_rect(kb.sel, &x, &y, &w, &h);
  float cx = x + w / 2 + dx * 60, cy = y + h / 2 + dy * 52;
  if (cy < 150) cy = 150 + 4 * 52 + 20;
  if (cy > 150 + 5 * 52) cy = 170;
  if (cx < 20) cx = 610;
  if (cx > 620) cx = 30;
  int best = kb.sel;
  float bd = 1e9;
  for (int k = 0; k < KB_N; k++) {
    kb_key_rect(k, &x, &y, &w, &h);
    float d = fabsf(x + w / 2 - cx) + 3 * fabsf(y + h / 2 - cy);
    if (k != kb.sel && d < bd) bd = d, best = k;
  }
  kb.sel = best;
}

// ================================================================ screens
enum { TAB_LIB, TAB_QUEUE, TAB_SLSK, TAB_SET, TAB_N };
static int tab = TAB_LIB;
static bool set_pause_game = true;
static int set_sel;
static char toast_[200];
static double toast_until;
static void toast(const char *t) { snprintf(toast_, sizeof toast_, "%s", t), toast_until = now() + 2.5; }
static void ini_load(void) {
  char p[400], v[16];
  snprintf(p, sizeof p, "%s/music.ini", dir_());
  char *b = slurp(p);
  set_pause_game = !(b && find(b, "pause_game", v, sizeof v) && *v == '0');
  free(b);
}
static __attribute__((unused)) void ini_save(void) {
  char p[400];
  snprintf(p, sizeof p, "%s/music.ini", dir_());
  FILE *f = fopen(p, "w");
  if (f) fprintf(f, "pause_game=%d\n", set_pause_game), fclose(f);
}

static void top_screen(void) { // now playing
  ox = 0;
  rect(X(0), Y(0), 640 * S, 480 * S, th.bg0);
  for (int y = 0; y < 480; y += 8) rect(X(0), Y(y), 640 * S, 4 * S, th.dark ? 0xFFFFFF06 : 0x0000000A); // DSi stripes
  text(X(24), Y(12), 19, true, th.accent, T("mus_title"), 0);
  status_bar();
  cover_update();
  float cx = 40, cy = 64, cs = 256;
  rrect(X(cx + 4), Y(cy + 6), cs * S, cs * S, 20 * S, 0x00000030);
  if (cover_ok) {
    image_smooth(cover_px, 256, 256, X(cx), Y(cy), cs * S, cs * S, 20 * S);
  } else { // a record
    rrect(X(cx), Y(cy), cs * S, cs * S, 20 * S, th.accent2);
    float r = cs * .42f, mx = cx + cs / 2, my = cy + cs / 2;
    rrect(X(mx - r), Y(my - r), 2 * r * S, 2 * r * S, r * S, 0x202329FF);
    for (int i = 1; i < 4; i++) {
      float q = r * (1 - i * .18f);
      rrect(X(mx - q), Y(my - q), 2 * q * S, 2 * q * S, q * S, i & 1 ? 0x2A2E35FF : 0x202329FF);
    }
    rrect(X(mx - r * .34f), Y(my - r * .34f), r * .68f * S, r * .68f * S, r * .34f * S, th.accent);
    rrect(X(mx - 5), Y(my - 5), 10 * S, 10 * S, 5 * S, 0x202329FF);
  }
  float tx = 324, tw = 296;
  if (st.count) {
    // title: up to three lines
    char words[160];
    snprintf(words, sizeof words, "%s", st.title);
    float y = 72;
    char line_[200] = "";
    int lines = 0;
    for (char *w = strtok(words, " "); w && lines < 3; w = strtok(NULL, " ")) {
      char t2[400];
      snprintf(t2, sizeof t2, "%s%s%s", line_, *line_ ? " " : "", w);
      if (text_w(28, true, t2) > tw * S && *line_) {
        text(X(tx), Y(y), 28, true, th.text, line_, 0), y += 36, lines++;
        snprintf(line_, sizeof line_, "%s", w);
      } else
        snprintf(line_, sizeof line_, "%s", t2);
    }
    if (*line_ && lines < 3) text_fit(X(tx), Y(y), 28, true, th.text, line_, tw * S, 0), y += 36;
    y += 8;
    if (*st.artist) text_fit(X(tx), Y(y), 20, false, th.accent, st.artist, tw * S, 0), y += 30;
    if (*st.album) text_fit(X(tx), Y(y), 17, false, th.dim, st.album, tw * S, 0), y += 26;
    char b[64];
    snprintf(b, sizeof b, "%d / %d", st.position + 1, st.count);
    text(X(tx), Y(290), 15, false, th.dim, b, 0);
    if (!strcmp(st.state, "pause")) text(X(620), Y(290), 15, true, th.dim, T("mus_paused"), 2);
  } else {
    text_fit(X(tx), Y(120), 24, true, th.text, T("mus_nothing"), tw * S, 0);
    text_fit(X(tx), Y(160), 17, false, th.dim, T("mus_pick_song"), tw * S, 0);
  }
  // progress
  float py = 346;
  double p = pos_now(), f = st.len > 0 ? p / st.len : 0;
  rrect(X(40), Y(py), 560 * S, 10 * S, 5 * S, th.inset);
  if (f > 0) rrect(X(40), Y(py), (f > 1 ? 1 : f) * 560 * S < 10 * S ? 10 * S : (f > 1 ? 1 : f) * 560 * S, 10 * S, 5 * S, th.accent);
  char a[16], b[16];
  fmt_time(p, a, sizeof a), fmt_time(st.len, b, sizeof b);
  text(X(40), Y(py + 16), 15, false, th.dim, a, 0);
  text(X(600), Y(py + 16), 15, false, th.dim, b, 2);
  // spectrum
  for (int i = 0; i < 16; i++) {
    float v = playing() ? st.levels[i] / 100.f : 0, h = 4 + v * 70, bx = 40 + i * 35.5f;
    rrect(X(bx), Y(468 - h), 28 * S, h * S, 5 * S, i % 2 ? th.accent : th.accent2);
  }
}

static void set_tab(int t) {
  if (t == TAB_LIB && tab != TAB_LIB) { // songs may have arrived from Soulseek meanwhile
    int keep = lib_sel;
    char here[1024];
    snprintf(here, sizeof here, "%s", cwd);
    lib_load(here);
    lib_sel = keep < nents ? keep : 0;
  }
  if (t == TAB_QUEUE && tab != TAB_QUEUE) q_sel = st.position; // start at the song that plays
  tab = t;
}
static void tabs_draw(void) {
  static const char *K[TAB_N] = {"mus_tab_library", "mus_tab_queue", "mus_tab_slsk", ""};
  rect(X(0), Y(0), 640 * S, 58 * S, th.bg1);
  rect(X(0), Y(58), 640 * S, 1 * S, th.line);
  float w = (640 - 16 - 3 * 8 - 64) / 3.f;
  for (int i = 0; i < TAB_N; i++) {
    float x = i < 3 ? 8 + i * (w + 8) : 640 - 8 - 58, ww = i < 3 ? w : 58;
    bool on = tab == i;
    if (on) rrect(X(x), Y(10), ww * S, 40 * S, 20 * S, th.accent);
    else card(X(x), Y(10), ww * S, 40 * S, 20 * S, th.card, th.line);
    if (i < 3) text_fit(X(x + ww / 2), Y(19), 17, true, on ? 0xFFFFFFFF : th.text, T(K[i]), (ww - 12) * S, 1);
    else icon_gear(x + ww / 2, 30, 13, on ? 0xFFFFFFFF : th.text, on ? th.accent : th.card);
    hit(x, 4, ww, 52, H_TAB, i);
  }
}
static void controls_draw(void) { // the DSi-style round buttons at the bottom
  float y = 384;
  rect(X(0), Y(y), 640 * S, 96 * S, th.bg1);
  rect(X(0), Y(y), 640 * S, 1 * S, th.line);
  float cy = y + 48;
  card(X(272), Y(cy - 40), 96 * S, 80 * S, 40 * S, th.accent, th.accent2);
  if (playing()) icon_pause(320, cy, 22, 0xFFFFFFFF);
  else icon_play(322, cy, 22, 0xFFFFFFFF);
  hit(268, cy - 44, 104, 88, H_PLAY, 0);
  for (int k = 0; k < 2; k++) {
    float x = k ? 392 : 168;
    card(X(x), Y(cy - 30), 80 * S, 60 * S, 30 * S, th.card, th.line);
    icon_skip(x + 40, cy, 15, th.text, k);
    hit(x - 4, cy - 34, 88, 68, k ? H_NEXT : H_PREV, 0);
  }
  Color sc = st.shuffle ? th.accent : th.dim, rc = st.repeat ? th.accent : th.dim;
  card(X(24), Y(cy - 26), 64 * S, 52 * S, 26 * S, st.shuffle ? th.inset : th.card, st.shuffle ? th.accent : th.line);
  icon_shuffle(56, cy, 15, sc);
  hit(20, cy - 30, 72, 60, H_SHUFFLE, 0);
  card(X(552), Y(cy - 26), 64 * S, 52 * S, 26 * S, st.repeat ? th.inset : th.card, st.repeat ? th.accent : th.line);
  icon_repeat(584, cy, 15, rc, st.repeat == 2);
  hit(548, cy - 30, 72, 60, H_REPEAT, 0);
  // seek strip just above
  double p = pos_now(), f = st.len > 0 ? p / st.len : 0;
  rect(X(0), Y(y - 6), 640 * S, 6 * S, th.inset);
  rect(X(0), Y(y - 6), (f > 1 ? 1 : f) * 640 * S, 6 * S, th.accent);
  hit(0, y - 16, 640, 20, H_SEEK, 0);
}
// a scrolling list between y0 and y1; rows of h; draws the rows through f
typedef void (*RowFn)(int i, float x, float y, float w, float h, bool sel);
static void list_draw(int n, int sel, float *scroll, float y0, float y1, float h, RowFn f) {
  float view_h = y1 - y0, maxs = n * h - view_h;
  if (maxs < 0) maxs = 0;
  if (sel >= 0) { // keep the selection visible
    if (sel * h < *scroll) *scroll = sel * h;
    if ((sel + 1) * h > *scroll + view_h) *scroll = (sel + 1) * h - view_h;
  }
  if (*scroll > maxs) *scroll = maxs;
  if (*scroll < 0) *scroll = 0;
  clip(X(0), Y(y0), 640 * S, view_h * S);
  int first = (int)(*scroll / h);
  for (int i = first; i < n && i * h - *scroll < view_h; i++) {
    float y = y0 + i * h - *scroll;
    f(i, 12, y, 616, h, i == sel);
    hit(12, y < y0 ? y0 : y, 616, (y + h > y1 ? y1 : y + h) - (y < y0 ? y0 : y), H_ROW, i);
  }
  clip_reset();
  if (maxs > 0) {
    float th_h = view_h * view_h / (n * h);
    rrect(X(632), Y(y0 + (view_h - th_h) * *scroll / maxs), 4 * S, th_h * S, 2 * S, th.line);
  }
}
static void row_bg(float x, float y, float w, float h, bool sel) {
  if (sel) rrect(X(x), Y(y + 3), w * S, (h - 6) * S, 14 * S, th.accent);
  else card(X(x), Y(y + 3), w * S, (h - 6) * S, 14 * S, th.card, th.line);
}
static void lib_row(int i, float x, float y, float w, float h, bool sel) {
  row_bg(x, y, w, h, sel);
  Color tc = sel ? 0xFFFFFFFF : th.text;
  if (ents[i].dir) icon_folder(x + 16, y + 14, 30, sel ? 0xFFFFFFFF : th.accent);
  else icon_note(x + 31, y + h / 2, 15, sel ? 0xFFFFFFFF : th.accent);
  char b[256];
  if (ents[i].dir) snprintf(b, sizeof b, "%s", ents[i].name);
  else display_name(ents[i].name, b, sizeof b);
  bool now_ = !ents[i].dir && st.index >= 0 && *st.path && strstr(st.path, ents[i].name) && !strncmp(st.path, cwd, strlen(cwd));
  text_fit(X(x + 60), Y(y + h / 2 - 12), 19, now_ || ents[i].dir, tc, b, (w - 80) * S, 0);
  if (now_ && playing()) icon_play(x + w - 22, y + h / 2, 9, tc);
}
static void q_row(int i, float x, float y, float w, float h, bool sel) {
  bool cur = i == st.position;
  row_bg(x, y, w, h, sel);
  Color tc = sel ? 0xFFFFFFFF : th.text;
  char b[256], n[16];
  const char *s = strrchr(qnames[i], '/');
  display_name(s ? s + 1 : qnames[i], b, sizeof b);
  snprintf(n, sizeof n, "%d", i + 1);
  text(X(x + 34), Y(y + h / 2 - 11), 16, false, sel ? 0xFFFFFFC0 : th.dim, n, 1);
  text_fit(X(x + 64), Y(y + h / 2 - 12), 19, cur, cur && !sel ? th.accent : tc, b, (w - 100) * S, 0);
  if (cur) (playing() ? icon_play : icon_pause)(x + w - 22, y + h / 2, 9, sel ? 0xFFFFFFFF : th.accent);
}
static void human_size(long long b, char *o, int cap) {
  if (b >= 1 << 30) snprintf(o, cap, "%.1f GB", b / 1073741824.0);
  else if (b >= 1 << 20) snprintf(o, cap, "%.1f MB", b / 1048576.0);
  else snprintf(o, cap, "%lld KB", b / 1024);
}
static void res_row(int i, float x, float y, float w, float h, bool sel) {
  Result *r = &res[i];
  row_bg(x, y, w, h, sel);
  Color tc = sel ? 0xFFFFFFFF : th.text, dc = sel ? 0xFFFFFFC0 : th.dim;
  char b[256], sz[32], info[160];
  display_name(r->name, b, sizeof b);
  text_fit(X(x + 16), Y(y + 10), 18, true, tc, b, (w - 110) * S, 0);
  human_size(r->size, sz, sizeof sz);
  const char *e = strrchr(r->name, '.');
  int n = snprintf(info, sizeof info, "%s · %s", r->user, sz);
  if (r->bitrate) n += snprintf(info + n, sizeof info - n, " · %d kbps", r->bitrate);
  else if (e) n += snprintf(info + n, sizeof info - n, " · %s", e + 1);
  if (r->duration) snprintf(info + n, sizeof info - n, " · %d:%02d", r->duration / 60, r->duration % 60);
  text_fit(X(x + 16), Y(y + 38), 14, false, dc, info, (w - 110) * S, 0);
  Color slot = r->slot ? 0x3FBF5FFF : 0xE8B020FF; // free slot now, or in a queue
  rrect(X(x + w - 84), Y(y + 18), 10 * S, 10 * S, 5 * S, slot);
  char q[32];
  if (r->slot) snprintf(q, sizeof q, "%s", T("mus_sk_free"));
  else snprintf(q, sizeof q, "%s %d", T("mus_sk_queue"), r->queue);
  text_fit(X(x + w - 68), Y(y + 13), 13, false, dc, q, 60 * S, 0);
  icon_down(x + w - 40, y + h / 2 + 8, 9, tc);
}
static void dl_row(int i, float x, float y, float w, float h, bool sel) {
  Download *d = &dls[i];
  row_bg(x, y, w, h, sel);
  Color tc = sel ? 0xFFFFFFFF : th.text, dc = sel ? 0xFFFFFFC0 : th.dim;
  char b[256], sz[32], info[200];
  display_name(d->name, b, sizeof b);
  text_fit(X(x + 16), Y(y + 9), 18, true, tc, b, (w - 32) * S, 0);
  human_size(d->size, sz, sizeof sz);
  char k[48];
  snprintf(k, sizeof k, "mus_dl_%s", d->state);
  const char *stt = T(k);
  if (!strcmp(stt, k)) stt = d->state;
  if (!strcmp(d->state, "queued") && *d->info) snprintf(info, sizeof info, "%s · %s · %s %s", d->user, sz, stt, d->info);
  else if (*d->info && strcmp(d->state, "done")) snprintf(info, sizeof info, "%s · %s · %s (%s)", d->user, sz, stt, T(d->info));
  else snprintf(info, sizeof info, "%s · %s · %s", d->user, sz, stt);
  text_fit(X(x + 16), Y(y + 36), 14, false, dc, info, (w - 32) * S, 0);
  float f = d->size > 0 ? (float)d->done / d->size : 0;
  rrect(X(x + 16), Y(y + h - 14), (w - 32) * S, 5 * S, 2.5f * S, sel ? 0xFFFFFF40 : th.inset);
  if (f > 0) rrect(X(x + 16), Y(y + h - 14), (w - 32) * f * S, 5 * S, 2.5f * S, !strcmp(d->state, "failed") ? 0xE04848FF : sel ? 0xFFFFFFFF : th.accent);
}

static void bottom_screen(void) {
  ox = dual ? 640 : 0;
  rect(X(0), Y(0), 640 * S, 480 * S, th.bg0);
  if (kb.open) {
    kb_draw();
    return;
  }
  tabs_draw();
  float y0 = 66, y1 = 372;
  if (tab == TAB_LIB) {
    bool root = !strcmp(cwd, music_root());
    char title[300];
    const char *b = strrchr(cwd, '/');
    snprintf(title, sizeof title, "%s", root ? T("mus_music_folder") : b ? b + 1 : cwd);
    if (!root) {
      card(X(12), Y(y0 + 2), 44 * S, 36 * S, 18 * S, th.card, th.line);
      tri(X(26), Y(y0 + 20), X(38), Y(y0 + 10), X(38), Y(y0 + 30), th.text);
      hit(8, y0 - 2, 56, 44, H_UP, 0);
    }
    text_fit(X(root ? 16 : 68), Y(y0 + 8), 18, true, th.dim, title, 540 * S, 0);
    if (!nents) {
      text_fit(X(320), Y(190), 18, true, th.text, T("mus_empty"), 600 * S, 1);
      char m[300];
      snprintf(m, sizeof m, T("mus_empty_hint"), music_root());
      text_fit(X(320), Y(222), 15, false, th.dim, m, 600 * S, 1);
    } else
      list_draw(nents, lib_sel, &lib_scroll, y0 + 44, y1, 60, lib_row);
  } else if (tab == TAB_QUEUE) {
    if (q_for != st.count) queue_load();
    if (!nq) text_fit(X(320), Y(200), 18, false, th.dim, T("mus_queue_empty"), 600 * S, 1);
    else list_draw(nq, q_sel, &q_scroll, y0, y1, 60, q_row);
  } else if (tab == TAB_SLSK) {
    if (now() - sk_read_at > .5) slsk_read();
    if (!*sk_user) { // not set up
      card(X(24), Y(90), 592 * S, 250 * S, 20 * S, th.card, th.line);
      text_fit(X(320), Y(112), 22, true, th.text, T("mus_sk_signin"), 560 * S, 1);
      const char *k[3] = {"mus_sk_about1", "mus_sk_about2", "mus_sk_about3"};
      for (int i = 0; i < 3; i++) text_fit(X(320), Y(156 + i * 28), 15, false, th.dim, T(k[i]), 560 * S, 1);
      rrect(X(200), Y(268), 240 * S, 50 * S, 25 * S, th.accent);
      text_fit(X(320), Y(281), 18, true, 0xFFFFFFFF, T("mus_sk_signin_btn"), 220 * S, 1);
      hit(196, 262, 248, 62, H_ACCOUNT, 0);
    } else {
      // search box, downloads button
      card(X(12), Y(y0 + 2), 470 * S, 46 * S, 23 * S, th.card, th.line);
      icon_search(40, y0 + 25, 11, th.dim);
      text_fit(X(60), Y(y0 + 13), 18, *sk_query, *sk_query ? th.text : th.dim, *sk_query ? sk_query : T("mus_search_hint"), 410 * S, 0);
      hit(8, y0 - 2, 478, 54, H_SEARCH, 0);
      int active = 0;
      for (int i = 0; i < ndls; i++) active += strcmp(dls[i].state, "done") && strcmp(dls[i].state, "failed");
      bool on = sk_dls;
      rrect(X(492), Y(y0 + 2), 136 * S, 46 * S, 23 * S, on ? th.accent : th.inset);
      icon_down(516, y0 + 23, 10, on ? 0xFFFFFFFF : th.text);
      char b[32];
      snprintf(b, sizeof b, "%s%s%d", T("mus_sk_dls"), active ? " " : "", active);
      if (!active) snprintf(b, sizeof b, "%s", T("mus_sk_dls"));
      text_fit(X(534), Y(y0 + 13), 16, true, on ? 0xFFFFFFFF : th.text, b, 88 * S, 0);
      hit(488, y0 - 2, 144, 54, H_DLS, 0);
      float ly = y0 + 56;
      // connection line
      char sline[200];
      const char *sk = !strcmp(sk_state, "online") ? NULL : !strcmp(sk_state, "connecting") ? T("mus_sk_connecting") : *sk_msg ? T(sk_msg) : T("mus_sk_offline");
      if (sk) {
        snprintf(sline, sizeof sline, "%s", sk);
        text_fit(X(20), Y(ly), 14, false, !strcmp(sk_state, "error") ? 0xE04848FF : th.dim, sline, 600 * S, 0);
        ly += 22;
      }
      if (sk_dls) {
        if (!ndls) text_fit(X(320), Y(220), 17, false, th.dim, T("mus_sk_no_dls"), 600 * S, 1);
        else list_draw(ndls, dl_sel, &dl_scroll, ly, y1, 70, dl_row);
      } else {
        if (!nres) text_fit(X(320), Y(220), 17, false, th.dim, *sk_query ? T("mus_sk_waiting") : T("mus_sk_tip"), 600 * S, 1);
        else list_draw(nres, res_sel, &res_scroll, ly, y1, 66, res_row);
      }
    }
  } else if (tab == TAB_SET) {
    const char *k[3] = {"mus_set_bg", "mus_set_pause", "mus_set_account"}, *h[3] = {"mus_set_bg_h", "mus_set_pause_h", "mus_set_account_h"};
    for (int i = 0; i < 3; i++) {
      float y = y0 + 8 + i * 96;
      bool sel = set_sel == i;
      card(X(12), Y(y), 616 * S, 86 * S, 16 * S, th.card, sel ? th.accent : th.line);
      text_fit(X(32), Y(y + 14), 19, true, i < 2 ? th.dim : th.text, T(k[i]), 440 * S, 0);
      char hint[300];
      if (i == 2 && *sk_user) snprintf(hint, sizeof hint, "%s: %s", T("mus_sk_user"), sk_user);
      else snprintf(hint, sizeof hint, "%s", T(h[i]));
      text_fit(X(32), Y(y + 48), 14, false, th.dim, hint, (i < 2 ? 480 : 570) * S, 0);
      if (i < 2) { // background play and the in-game panel: coming soon
        float cw = text_w(15, true, T("mus_soon")) / S + 28;
        rrect(X(608 - cw), Y(y + 27), cw * S, 32 * S, 16 * S, th.inset);
        text(X(608 - cw / 2), Y(y + 33), 15, true, th.dim, T("mus_soon"), 1);
      }
      hit(12, y, 616, 86, H_TOGGLE, i);
    }
  }
  controls_draw();
}

// the panel over a game: see-through black, the queue and the buttons
static int panel_sel = -1;
static void panel_screen(void) {
  ox = 0;
  fb_clear(0x000000B8);
  Color w = 0xFFFFFFFF, d = 0xFFFFFFA0;
  cover_update();
  if (cover_ok) image_smooth(cover_px, 256, 256, X(24), Y(20), 96 * S, 96 * S, 12 * S);
  else rrect(X(24), Y(20), 96 * S, 96 * S, 12 * S, th.accent), icon_note(72, 68, 26, w);
  text_fit(X(140), Y(26), 24, true, w, st.count ? st.title : T("mus_nothing"), 476 * S, 0);
  text_fit(X(140), Y(60), 17, false, d, st.artist, 476 * S, 0);
  double p = pos_now(), f = st.len > 0 ? p / st.len : 0;
  rrect(X(140), Y(96), 476 * S, 8 * S, 4 * S, 0xFFFFFF30);
  rrect(X(140), Y(96), (f > 1 ? 1 : f) * 476 * S, 8 * S, 4 * S, th.accent);
  char a[16], b[16];
  fmt_time(p, a, sizeof a), fmt_time(st.len, b, sizeof b);
  text(X(140), Y(106), 13, false, d, a, 0);
  text(X(616), Y(106), 13, false, d, b, 2);
  // queue
  if (q_for != st.count) queue_load();
  if (panel_sel < 0) panel_sel = st.position;
  float y0 = 136, y1 = 372, h = 46;
  static float sc;
  float view_h = y1 - y0;
  if (panel_sel * h < sc) sc = panel_sel * h;
  if ((panel_sel + 1) * h > sc + view_h) sc = (panel_sel + 1) * h - view_h;
  float maxs = nq * h - view_h;
  if (sc > maxs) sc = maxs;
  if (sc < 0) sc = 0;
  clip(X(0), Y(y0), 640 * S, view_h * S);
  for (int i = (int)(sc / h); i < nq && i * h - sc < view_h; i++) {
    float y = y0 + i * h - sc;
    bool sel = i == panel_sel, cur = i == st.position;
    if (sel) rrect(X(16), Y(y + 2), 608 * S, (h - 4) * S, 12 * S, 0xFFFFFF28);
    char nm[256];
    const char *s = strrchr(qnames[i], '/');
    display_name(s ? s + 1 : qnames[i], nm, sizeof nm);
    if (cur) icon_play(36, y + h / 2, 8, th.accent);
    text_fit(X(56), Y(y + 11), 18, cur, cur ? th.accent : w, nm, 550 * S, 0);
    hit(16, y, 608, h, H_ROW, i);
  }
  clip_reset();
  // buttons
  float cy = 420;
  rrect(X(272), Y(cy - 36), 96 * S, 72 * S, 36 * S, th.accent);
  if (playing()) icon_pause(320, cy, 20, w);
  else icon_play(322, cy, 20, w);
  hit(268, cy - 40, 104, 80, H_PLAY, 0);
  for (int k = 0; k < 2; k++) {
    float x = k ? 392 : 168;
    rrect(X(x), Y(cy - 28), 80 * S, 56 * S, 28 * S, 0xFFFFFF22);
    icon_skip(x + 40, cy, 14, w, k);
    hit(x - 4, cy - 32, 88, 64, k ? H_NEXT : H_PREV, 0);
  }
  rrect(X(24), Y(cy - 24), 110 * S, 48 * S, 24 * S, 0xFFFFFF22);
  text_fit(X(79), Y(cy - 11), 16, true, w, T("mus_back_game"), 100 * S, 1);
  hit(20, cy - 28, 118, 56, H_CLOSE, 0);
  card(X(520), Y(cy - 24), 52 * S, 48 * S, 24 * S, st.shuffle ? th.accent : 0xFFFFFF22, 0x00000000);
  icon_shuffle(546, cy, 13, w);
  hit(516, cy - 28, 60, 56, H_SHUFFLE, 0);
  card(X(580), Y(cy - 24), 52 * S, 48 * S, 24 * S, st.repeat ? th.accent : 0xFFFFFF22, 0x00000000);
  icon_repeat(606, cy, 13, w, st.repeat == 2);
  hit(576, cy - 28, 60, 56, H_REPEAT, 0);
}

static bool quit_;
static void draw_all(bool top, bool bottom) {
  if (bottom || panel_mode) nhits = 0; // only the bottom screen has buttons
  if (panel_mode) {
    panel_screen();
  } else {
    if (top && dual) top_screen();
    if (bottom) bottom_screen();
    if (*toast_ && now() < toast_until) {
      ox = dual ? 640 : 0;
      float w = text_w(16, true, toast_) / S + 40;
      if (w > 600) w = 600;
      rrect(X(320 - w / 2), Y(312), w * S, 44 * S, 22 * S, 0x202329E8);
      text_fit(X(320), Y(323), 16, true, 0xFFFFFFFF, toast_, (w - 24) * S, 1);
    }
  }
}

// ================================================================ input
static void kb_finish(bool ok) {
  kb.open = false;
  if (!ok) return;
  if (kb.purpose == 1 && *kb.text) {
    snprintf(sk_query, sizeof sk_query, "%s", kb.text);
    char l[200];
    snprintf(l, sizeof l, "search\t%s", kb.text);
    if (!slsk_send(l)) toast(T("mus_sk_failed"));
    sk_dls = false, res_sel = 0, res_scroll = 0;
  } else if (kb.purpose == 2 && *kb.text) {
    snprintf(kb_user, sizeof kb_user, "%s", kb.text);
    kb_open(3, "", true);
  } else if (kb.purpose == 3 && *kb.text) {
    char l[300];
    snprintf(l, sizeof l, "login\t%s\t%s", kb_user, kb.text);
    memset(kb.text, 0, sizeof kb.text);
    if (!slsk_send(l)) toast(T("mus_sk_failed"));
    snprintf(sk_user, sizeof sk_user, "%s", kb_user);
  }
}
static void activate_row(int i) {
  if (tab == TAB_LIB && i < nents) {
    if (ents[i].dir) {
      char p[1400];
      snprintf(p, sizeof p, "%s/%s", cwd, ents[i].name);
      lib_load(p);
    } else
      play_folder_from(i), q_for = -1;
  } else if (tab == TAB_QUEUE && i < nq) { // the list is in play order: the player finds the track by its file
    char req[1200];
    snprintf(req, sizeof req, "jumppath %s", qnames[i]);
    psend(req);
  } else if (tab == TAB_SLSK && !sk_dls && i < nres) {
    Result *r = &res[i];
    char l[800];
    snprintf(l, sizeof l, "download\t%s\t%s\t%lld", r->user, r->path, r->size);
    if (slsk_send(l)) {
      char m[300];
      snprintf(m, sizeof m, T("mus_sk_added"), r->name);
      toast(m);
    }
  } else if (tab == TAB_SLSK && sk_dls && i < ndls && !strcmp(dls[i].state, "failed")) {
    char l[32];
    snprintf(l, sizeof l, "retry\t%d", dls[i].id);
    slsk_send(l);
  }
}
static void lib_up(void) {
  if (!strcmp(cwd, music_root())) return;
  char p[1024], last[256];
  snprintf(p, sizeof p, "%s", cwd);
  char *s = strrchr(p, '/');
  if (!s) return;
  snprintf(last, sizeof last, "%s", s + 1);
  *s = 0;
  lib_load(p);
  for (int i = 0; i < nents; i++)
    if (!strcmp(ents[i].name, last)) lib_sel = i;
}
static void toggle_setting(int i) {
  if (i < 2) toast(T("mus_soon")); // background play and the in-game panel are not ready yet
  else if (i == 2)
    kb_open(2, sk_user, false);
}
static void tap(float x, float y) {
  for (int i = nhits - 1; i >= 0; i--) {
    Hit *h = &hits[i];
    if (x < h->x || y < h->y || x > h->x + h->w || y > h->y + h->h) continue;
    switch (h->kind) {
    case H_TAB: set_tab(h->arg); break;
    case H_ROW:
      if (panel_mode) {
        if (panel_sel == h->arg) {
          char r[1200];
          snprintf(r, sizeof r, "jumppath %s", qnames[h->arg]);
          psend(r);
        }
        panel_sel = h->arg;
        break;
      }
      {
        int *sel = tab == TAB_LIB ? &lib_sel : tab == TAB_QUEUE ? &q_sel : sk_dls ? &dl_sel : &res_sel;
        if (*sel == h->arg || tab == TAB_LIB) *sel = h->arg, activate_row(h->arg); // one tap opens folders and plays songs
        else *sel = h->arg;
      }
      break;
    case H_PLAY: psend("toggle"); break;
    case H_PREV: psend("prev"); break;
    case H_NEXT: psend("next"); break;
    case H_SHUFFLE: {
      char r[32];
      snprintf(r, sizeof r, "shuffle %d", !st.shuffle);
      psend(r);
      q_for = -1;
    } break;
    case H_REPEAT: {
      char r[32];
      snprintf(r, sizeof r, "repeat %d", (st.repeat + 1) % 3);
      psend(r);
    } break;
    case H_SEEK:
      if (st.len > 0) {
        char r[32];
        snprintf(r, sizeof r, "seek %.1f", (x - h->x) / h->w * st.len);
        psend(r);
      }
      break;
    case H_UP: lib_up(); break;
    case H_KEY: kb.sel = h->arg, kb_press(h->arg); break;
    case H_SEARCH: kb_open(1, sk_query, false); break;
    case H_DLS: sk_dls = !sk_dls; break;
    case H_ACCOUNT: kb_open(2, "", false); break;
    case H_TOGGLE: set_sel = h->arg, toggle_setting(h->arg); break;
    case H_CLOSE: quit_ = true; break;
    }
    return;
  }
}
static void list_move(int d) {
  int *sel, n;
  if (panel_mode) sel = &panel_sel, n = nq;
  else if (tab == TAB_LIB) sel = &lib_sel, n = nents;
  else if (tab == TAB_QUEUE) sel = &q_sel, n = nq;
  else if (tab == TAB_SLSK) sel = sk_dls ? &dl_sel : &res_sel, n = sk_dls ? ndls : nres;
  else sel = &set_sel, n = 3;
  if (!n) return;
  *sel += d;
  if (*sel < 0) *sel = 0;
  if (*sel >= n) *sel = n - 1;
}
static void button(int code) {
  if (kb.open) {
    if (code == PAD_UP) kb_move(0, -1);
    else if (code == PAD_DOWN) kb_move(0, 1);
    else if (code == PAD_LEFT) kb_move(-1, 0);
    else if (code == PAD_RIGHT) kb_move(1, 0);
    else if (code == PAD_A) kb_press(kb.sel);
    else if (code == PAD_B) kb_press(KB_DEL);
    else if (code == PAD_Y) kb_press(KB_SPACE);
    else if (code == PAD_X || code == PAD_SELECT) kb.shift = !kb.shift;
    else if (code == PAD_START) kb_finish(true);
    else if (code == PAD_L1) kb_finish(false);
    return;
  }
  if (panel_mode) {
    if (code == PAD_UP) list_move(-1);
    else if (code == PAD_DOWN) list_move(1);
    else if (code == PAD_A && panel_sel >= 0 && panel_sel < nq) {
      char r[1200];
      snprintf(r, sizeof r, "jumppath %s", qnames[panel_sel]);
      psend(r);
    } else if (code == PAD_X) psend("toggle");
    else if (code == PAD_LEFT || code == PAD_L2) psend("prev");
    else if (code == PAD_RIGHT || code == PAD_R2) psend("next");
    else if (code == PAD_Y) {
      char r[32];
      snprintf(r, sizeof r, "shuffle %d", !st.shuffle);
      psend(r), q_for = -1;
    } else if (code == PAD_B || code == PAD_START || (code == PAD_R3 && pad_held(PAD_MODE)) || (code == PAD_MODE && pad_held(PAD_R3)))
      quit_ = true;
    return;
  }
  switch (code) {
  case PAD_UP: list_move(-1); break;
  case PAD_DOWN: list_move(1); break;
  case PAD_LEFT: list_move(-6); break;
  case PAD_RIGHT: list_move(6); break;
  case PAD_L1: set_tab((tab + TAB_N - 1) % TAB_N); break;
  case PAD_R1: set_tab((tab + 1) % TAB_N); break;
  case PAD_L2: psend("prev"); break;
  case PAD_R2: psend("next"); break;
  case PAD_X: psend("toggle"); break;
  case PAD_START: quit_ = true; break;
  case PAD_A:
    if (tab == TAB_LIB) activate_row(lib_sel);
    else if (tab == TAB_QUEUE) activate_row(q_sel);
    else if (tab == TAB_SLSK && !*sk_user) kb_open(2, "", false);
    else if (tab == TAB_SLSK) activate_row(sk_dls ? dl_sel : res_sel);
    else toggle_setting(set_sel);
    break;
  case PAD_B:
    if (tab == TAB_LIB) lib_up();
    else if (tab == TAB_SLSK && sk_dls) sk_dls = false;
    break;
  case PAD_Y:
    if (tab == TAB_SLSK && *sk_user) kb_open(1, sk_query, false);
    else {
      char r[32];
      snprintf(r, sizeof r, "shuffle %d", !st.shuffle);
      psend(r), q_for = -1;
    }
    break;
  case PAD_SELECT:
    if (tab == TAB_SLSK) sk_dls = !sk_dls;
    break;
  }
}
static int key_to_pad(SDL_Keycode k) { // PC tests
  switch (k) {
  case SDLK_UP: return PAD_UP;
  case SDLK_DOWN: return PAD_DOWN;
  case SDLK_LEFT: return PAD_LEFT;
  case SDLK_RIGHT: return PAD_RIGHT;
  case SDLK_RETURN: return PAD_A;
  case SDLK_BACKSPACE: return PAD_B;
  case SDLK_x: return PAD_X;
  case SDLK_y: return PAD_Y;
  case SDLK_q: return PAD_L1;
  case SDLK_w: return PAD_R1;
  case SDLK_a: return PAD_L2;
  case SDLK_s: return PAD_R2;
  case SDLK_ESCAPE: return PAD_START;
  case SDLK_TAB: return PAD_SELECT;
  }
  return 0;
}

static void save_ppm(const char *path) {
  FILE *f = fopen(path, "wb");
  if (!f) return;
  fprintf(f, "P6\n%d %d\n255\n", FW, FH);
  for (int i = 0; i < FW * FH; i++) {
    uint32_t a = fb[i] >> 24, c = fb[i];
    // see-through frames are shown over a grey checker so tests can see them
    int bg = ((i % FW / 16) + (i / FW / 16)) & 1 ? 0x70 : 0x50;
    unsigned char o[3] = {(c >> 16 & 255) + bg * (255 - a) / 255, (c >> 8 & 255) + bg * (255 - a) / 255, (c & 255) + bg * (255 - a) / 255};
    fwrite(o, 1, 3, f);
  }
  fclose(f);
}

int main(int argc, char **argv) {
  ssize_t sl = readlink("/proc/self/exe", self_, sizeof self_ - 1);
  self_[sl > 0 ? sl : 0] = 0;
  if (!*self_) snprintf(self_, sizeof self_, "%s", argv[0]);
  const char *shot = NULL;
  int W = 0, H = 0;
  float taps[8][2];
  int ntaps = 0, keys[16], nkeys = 0;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--daemon")) return daemon_main();
    if (!strcmp(argv[i], "--cmd") && i + 1 < argc) {
      static char r[1 << 16];
      char req[4096];
      snprintf(req, sizeof req, "%s", argv[i + 1]);
      for (char *p = req; *p; p++)
        if (*p == '|') *p = '\n';
      if (!music_cmd(req, r, sizeof r)) return 1;
      fputs(r, stdout);
      return 0;
    }
    if (!strcmp(argv[i], "--panel")) panel_mode = true;
    else if (!strcmp(argv[i], "--size") && i + 1 < argc) sscanf(argv[++i], "%dx%d", &W, &H);
    else if (!strcmp(argv[i], "--shot") && i + 1 < argc) shot = argv[++i];
    else if (!strcmp(argv[i], "--tab") && i + 1 < argc) tab = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--tap") && i + 1 < argc && ntaps < 8) sscanf(argv[++i], "%f,%f", &taps[ntaps][0], &taps[ntaps][1]), ntaps++;
    else if (!strcmp(argv[i], "--key") && i + 1 < argc && nkeys < 16) keys[nkeys++] = strtol(argv[++i], NULL, 0);
  }
  signal(SIGPIPE, SIG_IGN);
  signal(SIGCHLD, SIG_IGN);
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
  theme_load();
  ini_load();
  snprintf(p1, sizeof p1, "%s/fonts/Medium.ttf", theme);
  snprintf(p2, sizeof p2, "%s/fonts/Bold.ttf", theme);
  if (!fonts_load(p1, p2)) {
    fprintf(stderr, "music: fonts not found in %s/fonts\n", theme);
    return 1;
  }
  mkdir(music_root(), 0755);
  lib_load(music_root());
  psend("status");
  if (!W) W = panel_mode ? 640 : 1280, H = 480;

  if (shot) { // headless frame for tests
    fb_init(W, H);
    dual = !panel_mode && W >= H * 2;
    if (dual) S = H / 480.f;
    slsk_read();
    draw_all(true, true);
    for (int i = 0; i < nkeys; i++) button(keys[i]), draw_all(true, true);
    for (int i = 0; i < ntaps; i++) {
      tap(taps[i][0] * S, taps[i][1] * S);
      if (tab == TAB_SLSK) slsk_read();
      draw_all(true, true);
    }
    save_ppm(shot);
    return 0;
  }

  if (panel_mode) {
    SDL_SetHint("SDL_VIDEO_WAYLAND_WMCLASS", "frieNDS-music-panel");
    SDL_SetHint("SDL_VIDEO_EGL_ALLOW_TRANSPARENCY", "1"); // see-through over the game where the compositor allows it
  } else
    SDL_SetHint("SDL_VIDEO_WAYLAND_WMCLASS", "frieNDS-music");
  SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
  if (SDL_Init(SDL_INIT_VIDEO) < 0) {
    fprintf(stderr, "music: %s\n", SDL_GetError());
    return 1;
  }
  SDL_Window *win = SDL_CreateWindow(panel_mode ? "frieNDS music panel" : "frieNDS music", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, W, H, 0);
  if (!win) {
    fprintf(stderr, "music: %s\n", SDL_GetError());
    return 1;
  }
  SDL_Renderer *ren = SDL_CreateRenderer(win, -1, 0);
  SDL_Texture *tex = NULL;
  int tw = 0, th_ = 0;
  if (pad_open() && panel_mode) pad_grab(true); // over a game the buttons are ours until the panel closes
  if (!panel_mode) { // the in-game panel does not open over the app itself
    FILE *pf = fopen("/tmp/frieNDS-music-app.pid", "w");
    if (pf) fprintf(pf, "%d\n", getpid()), fclose(pf);
  }
  double last_status = 0, last_top = 0, opened = now();
  bool top_dirty = true, bot_dirty = true;
  float down_x = 0, down_y = 0, last_y = 0;
  bool down = false, dragged = false;
  int repeat_code = 0;
  double repeat_at = 0;
  while (!quit_) {
    int ow, oh;
    SDL_GetRendererOutputSize(ren, &ow, &oh);
    if (ow != tw || oh != th_) {
      if (tex) SDL_DestroyTexture(tex);
      tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, ow, oh);
      SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_NONE);
      fb_init(ow, oh);
      dual = !panel_mode && ow >= oh * 2;
      if (dual) S = oh / 480.f;
      tw = ow, th_ = oh, top_dirty = bot_dirty = true;
    }
    SDL_Event e;
    if (SDL_WaitEventTimeout(&e, 33)) do {
        float x = -1, y = -1;
        int kind = 0;
        if (e.type == SDL_QUIT) quit_ = true;
        else if (e.type == SDL_KEYDOWN) {
          int c = key_to_pad(e.key.keysym.sym);
          if (c) button(c), top_dirty = bot_dirty = true;
        } else if (e.type == SDL_FINGERDOWN || e.type == SDL_FINGERMOTION || e.type == SDL_FINGERUP) {
          x = e.tfinger.x * FW, y = e.tfinger.y * FH;
          kind = e.type == SDL_FINGERDOWN ? 1 : e.type == SDL_FINGERMOTION ? 2 : 3;
        } else if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP || (e.type == SDL_MOUSEMOTION && down)) {
          int ww, wh;
          SDL_GetWindowSize(win, &ww, &wh);
          int mx = e.type == SDL_MOUSEMOTION ? e.motion.x : e.button.x, my = e.type == SDL_MOUSEMOTION ? e.motion.y : e.button.y;
          x = mx * (float)FW / ww, y = my * (float)FH / wh;
          kind = e.type == SDL_MOUSEBUTTONDOWN ? 1 : e.type == SDL_MOUSEMOTION ? 2 : 3;
        } else if (e.type == SDL_WINDOWEVENT)
          top_dirty = bot_dirty = true;
        if (kind == 1) down = true, dragged = false, down_x = x, down_y = y, last_y = y, (void)down_x;
        if (kind == 2 && down) {
          if (fabsf(y - down_y) > 12 * S) dragged = true;
          if (dragged) { // drag scrolls the list under the finger
            float d = (y - last_y) / S;
            if (panel_mode) {
            } else if (tab == TAB_LIB) lib_scroll -= d, lib_sel = -1;
            else if (tab == TAB_QUEUE) q_scroll -= d, q_sel = -1;
            else if (tab == TAB_SLSK && sk_dls) dl_scroll -= d, dl_sel = -1;
            else if (tab == TAB_SLSK) res_scroll -= d, res_sel = -1;
            bot_dirty = true;
          }
          last_y = y;
        }
        if (kind == 3 && down) {
          down = false;
          if (!dragged) tap(x, y), top_dirty = bot_dirty = true;
          if (lib_sel < 0) lib_sel = 0;
          if (q_sel < 0) q_sel = 0;
        }
      } while (SDL_PollEvent(&e));
    int code, value;
    while (pad_next(&code, &value)) {
      if (value == 1) button(code), repeat_code = code, repeat_at = now() + .4, top_dirty = bot_dirty = true;
      else if (value == 0 && code == repeat_code) repeat_code = 0;
    }
    if (repeat_code && (repeat_code == PAD_UP || repeat_code == PAD_DOWN || (kb.open && repeat_code >= PAD_UP)) && now() > repeat_at)
      button(repeat_code), repeat_at = now() + .09, bot_dirty = true;
    double t = now();
    if (t - last_status > (playing() ? .12 : .5)) {
      char old_path[1024];
      int old_count = st.count;
      snprintf(old_path, sizeof old_path, "%s", st.path);
      psend("status");
      last_status = t;
      if (strcmp(old_path, st.path) || old_count != st.count) top_dirty = bot_dirty = true, panel_sel = panel_mode && strcmp(old_path, st.path) ? st.position : panel_sel;
      if (!st.ok && panel_mode && t - opened > 2) quit_ = true; // the player is gone
    }
    if (playing() && t - last_top > .066) top_dirty = true, last_top = t; // progress and spectrum
    if (tab == TAB_SLSK && !panel_mode && t - sk_read_at > .5) slsk_read(), bot_dirty = true;
    if (kb.open) bot_dirty = true;                                         // cursor blink
    if (*toast_ && t < toast_until + .1) bot_dirty = true;
    if (panel_mode && playing()) bot_dirty = true;
    if (!playing() && !panel_mode && !bot_dirty && t - last_top > 1) top_dirty = true, last_top = t; // the clock
    if (top_dirty || bot_dirty) {
      bool top = top_dirty || panel_mode, bot = bot_dirty || panel_mode;
      draw_all(top, bot);
      if (panel_mode || !dual || (top && bot)) SDL_UpdateTexture(tex, NULL, fb, FW * 4);
      else {
        SDL_Rect r = {top ? 0 : FW / 2, 0, FW / 2, FH};
        SDL_UpdateTexture(tex, &r, fb + r.x, FW * 4);
      }
      SDL_SetRenderDrawColor(ren, 0, 0, 0, 0);
      SDL_RenderClear(ren);
      SDL_RenderCopy(ren, tex, NULL, NULL);
      SDL_RenderPresent(ren);
      top_dirty = bot_dirty = false;
    }
  }
  if (panel_mode) pad_grab(false);
  else {
    unlink("/tmp/frieNDS-music-app.pid");
    if (!st.background) music_cmd("quit", NULL, 0); // without background play the music ends with the app
  }
  pad_close();
  SDL_Quit();
  return 0;
}
