#include "common.h"
#include <pthread.h>
#include <sys/wait.h>
#define EXPORT __attribute__((visibility("default")))
// ES'nin cagirdigi islevlerin onune gecen kancalar.
static SDL_Window *window_;
static SDL_GLContext context_;
static bool disabled;
// ---- ertelenen kapatma isleri: oyun acilirken ES penceresini kapatir; animasyon bitene dek bekletilir
typedef struct {
  int is;
  void *p;
  Uint32 b;
} Deferred;
static Deferred deferred[64];
static int ne;
enum { D_JOYSTICK, D_SUBSYSTEM, D_CONTEXT, D_WINDOW, D_QUIT };
static void defer(int is, void *p, Uint32 b) {
  if (ne < 64) deferred[ne++] = (Deferred){is, p, b};
}
static void run_deferred(void) {
  int n = ne;
  ne = 0;
  for (int i = 0; i < n; i++) {
    Deferred *e = &deferred[i];
    switch (e->is) {
    case D_JOYSTICK: REAL(SDL_JoystickClose)(e->p); break;
    case D_SUBSYSTEM: REAL(SDL_QuitSubSystem)(e->b); break;
    case D_CONTEXT:
      if (context_ == e->p) {
        gfx_release();
        context_ = NULL;
      }
      REAL(SDL_GL_DeleteContext)(e->p);
      break;
    case D_WINDOW:
      if (window_ == e->p) window_ = NULL;
      REAL(SDL_DestroyWindow)(e->p);
      break;
    case D_QUIT: REAL(SDL_Quit)();
    }
  }
}
#define FLUSH_DEFERRED()                                                                                                         \
  do {                                                                                                                           \
    if (ne) run_deferred();                                                                                                      \
  } while (0)
void SDL_JoystickClose(SDL_Joystick *j) {
  if (disabled || !window_) REAL(SDL_JoystickClose)(j);
  else defer(D_JOYSTICK, j, 0);
}
void SDL_QuitSubSystem(Uint32 f) {
  if (disabled || !window_ || !(f & SDL_INIT_JOYSTICK)) REAL(SDL_QuitSubSystem)(f);
  else defer(D_SUBSYSTEM, NULL, f);
}
void SDL_GL_DeleteContext(SDL_GLContext c) {
  if (disabled || c != context_) REAL(SDL_GL_DeleteContext)(c);
  else defer(D_CONTEXT, c, 0);
}
void SDL_DestroyWindow(SDL_Window *w) {
  if (disabled || w != window_) REAL(SDL_DestroyWindow)(w);
  else defer(D_WINDOW, w, 0);
}
void SDL_Quit(void) {
  if (disabled || !ne) REAL(SDL_Quit)();
  else defer(D_QUIT, NULL, 0);
}
int SDL_Init(Uint32 f) {
  FLUSH_DEFERRED();
  return REAL(SDL_Init)(f);
}
int SDL_InitSubSystem(Uint32 f) {
  if (f & (SDL_INIT_JOYSTICK | SDL_INIT_VIDEO)) FLUSH_DEFERRED();
  return REAL(SDL_InitSubSystem)(f);
}
SDL_Window *SDL_CreateWindow(const char *t, int x, int y, int g, int yk, Uint32 f) {
  FLUSH_DEFERRED();
  SDL_Window *w = REAL(SDL_CreateWindow)(t, x, y, g, yk, f);
  if (f & SDL_WINDOW_OPENGL) window_ = w;
  return w;
}
SDL_GLContext SDL_GL_CreateContext(SDL_Window *w) {
  SDL_GLContext c = REAL(SDL_GL_CreateContext)(w);
  if (w == window_) context_ = c;
  return c;
}

// ---- tema renkleri
const char *const LOOK_KEYS[4] = {"acik", "koyu", "sicak", "gece"}, *const ACCENT_KEYS[8] = {"turkuaz", "mavi", "mor", "pembe", "kirmizi", "turuncu", "yesil", "gri"};
void theme_apply(const char *look_key, const char *accent_key) {
  static const Color A[8][2] = {{0x0FA3B8FF, 0x0B6E86FF}, {0x2C7BE0FF, 0x1C4FA0FF}, {0x7D57D1FF, 0x51369AFF}, {0xE0518FFF, 0xA8316AFF},
                                {0xD93A3AFF, 0x9A2430FF}, {0xE57A1FFF, 0xB04E14FF}, {0x3A9E4FFF, 0x236B3AFF}, {0x66707DFF, 0x3F4752FF}};
  static const struct {
    const char *look;
    bool dark;
    Color text, dim, outline, card, bg0, bg1, inset;
  } L[4] = {{"light", false, 0x2E343CFF, 0x6B7480FF, 0xB4BAC4FF, 0xFFFFFFFF, 0xF1F3F6FF, 0xD9DDE3FF, 0xE1E5EAFF},
            {"dark", true, 0xF1F3F5FF, 0xA8B0BBFF, 0x6A727FFF, 0x454B55FF, 0x2B2F36FF, 0x202329FF, 0x363B43FF},
            {"warm", false, 0x4A3626FF, 0x8A735CFF, 0xCDB894FF, 0xFFFBF4FF, 0xFAF1E2FF, 0xEBDCC4FF, 0xF1E5D2FF},
            {"night", true, 0xE6E8EBFF, 0x8C939DFF, 0x4A505AFF, 0x1E2126FF, 0x141619FF, 0x0B0C0EFF, 0x1A1C20FF}};
  int l = 0, a = 0;
  for (int i = 0; i < 4; i++)
    if (!strcmp(LOOK_KEYS[i], look_key)) l = i;
  for (int i = 0; i < 8; i++)
    if (!strcmp(ACCENT_KEYS[i], accent_key)) a = i;
  theme.dark_ = L[l].dark;
  snprintf(theme.look, sizeof theme.look, "%s", L[l].look);
  theme.accent = A[a][0], theme.accent_dark = A[a][1];
  theme.draw_text = L[l].text, theme.text_dim = L[l].dim, theme.outline = L[l].outline, theme.card = L[l].card;
  theme.bg0 = L[l].bg0, theme.bg1 = L[l].bg1, theme.inset = L[l].inset;
}
static void theme_load(void) {
  char s[32], r[32];
  es_setting("subset.gorunum", "acik", s, 32);
  es_setting("ThemeColorSet", "turkuaz", r, 32);
  theme_apply(s, r);
}
void profile_write(SDL_Window *w);
void prepare(void) {
  volume_watch_start();
  settings_load();
  lang_load();
  theme_load();
  bindings_load();
}

// ---- ES'ye verilecek olaylar
static SDL_Event queue_[256];
static int kb, ks;
static double hold_until;
static bool open_account, text_popup;
void es_push_event(const SDL_Event *e) {
  if ((ks + 1) % 256 != kb) {
    queue_[ks] = *e;
    ks = (ks + 1) % 256;
  }
}
static void tap_button(int t) {
  SDL_Event e;
  button_event(t, true, &e);
  es_push_event(&e);
  button_event(t, false, &e);
  es_push_event(&e);
}
// Gorunum isareti: tema alt panelin sol alt kosesine 3x3 piksellik, zemine cok yakin renkte bir kare koyar
static int view_marker(void) {
  int c = read_pixel(BOTTOM, 1.5f, 478.5f), r = c >> 16, g = c >> 8 & 255, b = c & 255; // kirmizi-yesil farki gorunum kodudur
  if (abs(g - b) > 2) return 0;
  int f = r - g;
  for (int i = 1; i <= 3; i++)
    if (abs(f - i * 8) <= 2) return i;
  return 0;
}
static struct {
  bool present;
  float x, y;
  int px, py;
  double t;
  bool moved;
} touch_;
static SDL_Event pending;
static double pending_since;
static int pending_kind; // 1: A basildi, 2: dokunma birakildi
// true: olay ES'ye gitmesin
static bool filter_event(SDL_Event *e) {
  if (kb_is_open()) return kb_event(e);
  switch (e->type) {
  case SDL_JOYDEVICEADDED:
  case SDL_JOYDEVICEREMOVED: hold_until = -1; break; // esleme bir sonraki karede yenilenir
  case SDL_KEYDOWN:
    if (e->key.repeat) break; // fallthrough
  case SDL_JOYBUTTONDOWN:
  case SDL_JOYHATMOTION: {
    bool b;
    int t = button_from_event(e, &b);
    if (b && t) {
      vibrate_menu();
      {
        if (t == K_A && !pending_kind) {
          pending = *e;
          pending_since = now_sec();
          pending_kind = 1;
          return true;
        }
      }
    }
    break;
  }
  case SDL_MOUSEBUTTONDOWN: {
    int p;
    float x, y;
    touch_.present = e->button.button == SDL_BUTTON_LEFT && panel_hit(e->button.x, e->button.y, &p, &x, &y) && p == BOTTOM;
    touch_.x = x;
    touch_.y = y;
    touch_.px = e->button.x;
    touch_.py = e->button.y;
    touch_.moved = false;
    touch_.t = now_sec();
    break;
  }
  case SDL_MOUSEMOTION:
    if (touch_.present && abs(e->motion.x - touch_.px) + abs(e->motion.y - touch_.py) > 14 * scale) touch_.moved = true;
    break;
  case SDL_MOUSEBUTTONUP:
    if (touch_.present && !touch_.moved) {
      vibrate_menu();
      touch_.present = false;
      pending = *e;
      pending_since = now_sec();
      pending_kind = 2;
      return true;
    }
    touch_.present = false;
    break;
  }
  return false;
}
static void send_drag(float path) { // ES'ye "parmak yol kadar kaydi ve kalkti" der; 0: yerine geri doner, yani dokunus iptal olur
  SDL_Event m;
  int x0 = pending.button.x;
  float steps[4] = {path / 4, path / 2, path * .75f, path};
  if (path == 0) {
    steps[0] = 24 * scale;
    steps[1] = 40 * scale;
    steps[2] = 16 * scale;
    steps[3] = 0;
  }
  for (int k = 0; k < 4; k++) {
    memset(&m, 0, sizeof m);
    m.type = SDL_MOUSEMOTION;
    m.motion.windowID = pending.button.windowID;
    m.motion.which = pending.button.which;
    m.motion.state = SDL_BUTTON_LMASK;
    m.motion.x = x0 + steps[k];
    m.motion.y = pending.button.y;
    m.motion.xrel = steps[k] - (k ? steps[k - 1] : 0);
    es_push_event(&m);
  }
  m = pending;
  m.button.x = x0 + path;
  es_push_event(&m);
}
static void resolve_pending(void) { // bekletilen olay, ekrandaki goruntuye gore cozulur
  int i = view_marker(), is = pending_kind;
  pending_kind = 0;
  capture_frame(); // oyun acilirsa animasyon bu kareden baslar
  if (is == 1) {
    if (i == 2) open_account = true;
    else es_push_event(&pending);
    return;
  }
  bool on_row = touch_.y > 185 && touch_.y < 310, on_button = touch_.y > 345 && touch_.y < 402;
  float scroll_y = touch_.x - 320;
  if (i == 2 && ((on_row && fabsf(scroll_y) < 66) || (on_button && fabsf(scroll_y) < 96))) {
    open_account = true;
    send_drag(0);
  } else if (i && on_row && fabsf(scroll_y) > 66)
    send_drag((scroll_y > 0 ? -1 : 1) * (CLAMP((int)lroundf(fabsf(scroll_y) / 128), 1, 2) - .42f) * 128 *
              scale); // yandaki simge: ES bunu yok sayar ya da ortadakini acar
  else es_push_event(&pending);
}
int SDL_PollEvent(SDL_Event *e) {
  FLUSH_DEFERRED();
  if (disabled || !e || !window_) return REAL(SDL_PollEvent)(e);
  if (pending_kind) {
    if (now_sec() - pending_since < .12) return 0;
    es_push_event(&pending);
    pending_kind = 0;
  } // cizim durmus (uyku): beklemeden gec
  for (;;) {
    if (kb != ks && now_sec() >= hold_until) {
      *e = queue_[kb];
      kb = (kb + 1) % 256;
      if (e->type == SDL_JOYBUTTONUP || e->type == SDL_JOYHATMOTION || e->type == SDL_KEYUP) hold_until = now_sec() + .02;
      return 1;
    }
    if (!REAL(SDL_PollEvent)(e)) return 0;
    if (!filter_event(e)) return 1;
    if (pending_kind) return 0;
  }
}
int SDL_WaitEventTimeout(SDL_Event *e, int ms) {
  FLUSH_DEFERRED();
  if (disabled || !e) return REAL(SDL_WaitEventTimeout)(e, ms);
  if (kb != ks) return SDL_PollEvent(e);
  if (volume_osd_active() && (ms < 0 || ms > 16)) ms = 16; // keep drawing while the volume indicator moves
  if (!REAL(SDL_WaitEventTimeout)(e, ms)) return 0;
  if (!filter_event(e)) return 1;
  memset(e, 0, sizeof *e);
  e->type = SDL_USEREVENT + 999;
  return 1;
}

// ---- yazi girisi
void SDL_StartTextInput(void) {
  if (disabled || !window_) {
    REAL(SDL_StartTextInput)();
    return;
  }
  SDL_EventState(SDL_TEXTINPUT, SDL_ENABLE);
  kb_open_es();
}
void SDL_StopTextInput(void) {
  if (kb_es_mode()) kb_close();
  else REAL(SDL_StopTextInput)();
}
SDL_bool SDL_IsTextInputActive(void) { return !disabled ? SDL_TRUE : REAL(SDL_IsTextInputActive)(); }
EXPORT char *gettext(const char *k) {
  if (k && *k == 'D' && !disabled && !strcmp(k, "DISCARD CHANGES")) text_popup = true;
  return REAL(gettext)(k);
}

EXPORT int Mix_PlayChannel(int c, void *s, int l) {
  if (!disabled && !kb_is_open()) vibrate_menu();
  return ((int (*)(int, void *, int))real_symbol("Mix_PlayChannel"))(c, s, l);
}
EXPORT int Mix_PlayChannelTimed(int c, void *s, int l, int t) {
  if (!disabled && !kb_is_open()) vibrate_menu();
  return ((int (*)(int, void *, int, int))real_symbol("Mix_PlayChannelTimed"))(c, s, l, t);
}

void SDL_GL_SwapWindow(SDL_Window *w) {
  if (disabled || w != window_) {
    REAL(SDL_GL_SwapWindow)(w);
    return;
  }
  static int frame_;
  if (!frame_++) {
    update_layout(w);
    prepare();
  } else if (frame_ == 30 && access(BASE_DIR "/avatar_full.png", F_OK)) profile_write(w);
  else if (hold_until < 0) {
    hold_until = 0;
    bindings_load();
  }
  if (text_popup) {
    text_popup = false;
    tap_button(K_A);
  } // pencere acildi: yazi alanina girip klavyeyi getirir
  if (pending_kind) resolve_pending();
  if (kb_es_mode()) {
    capture_frame();
    if (gfx_begin(w)) {
      kb_draw();
      gfx_end();
    }
  }
  if (open_account) {
    open_account = false;
    capture_frame();
    REAL(SDL_GL_SwapWindow)(w);
    prepare();
    account_run(w);
    bindings_load();
    return;
  }
  if (volume_osd_active() && gfx_begin(w)) {
    volume_osd_draw();
    gfx_end();
  }
  REAL(SDL_GL_SwapWindow)(w);
}

// ---- oyun acma
static void *warm_thread(void *a) { // dosyalar animasyon sirasinda bellege alinir
  char *y = a;
  int f = open(y, O_RDONLY | O_CLOEXEC);
  if (f >= 0) {
    posix_fadvise(f, 0, 256 << 20, POSIX_FADV_WILLNEED);
    close(f);
  }
  free(y);
  return NULL;
}
static void warm_up(const char *y) {
  pthread_t t;
  if (!pthread_create(&t, NULL, warm_thread, strdup(y))) pthread_detach(t);
}
static bool parse_rom(const char *k, char *rom, int n, char *sysname,
                      int ns) { // "... runemu.sh <kacisli yol> -P<sistem> --core=..."
  const char *p = strstr(k, "runemu.sh ");
  if (!p) return false;
  p += 10;
  while (*p == ' ') p++;
  int i = 0;
  char t = 0;
  for (; *p && i < n - 1; p++) {
    if (t) {
      if (*p == t) t = 0;
      else if (*p == '\\' && t == '"' && p[1]) rom[i++] = *++p;
      else rom[i++] = *p;
    } else if (*p == '\\' && p[1]) rom[i++] = *++p;
    else if (*p == '\'' || *p == '"') t = *p;
    else if (*p == ' ') break;
    else rom[i++] = *p;
  }
  rom[i] = 0;
  if (*rom != '/') return false;
  *sysname = 0;
  p = strstr(p, "-P");
  if (p) {
    p += 2;
    for (i = 0; *p && *p != ' ' && i < ns - 1; p++)
      if (*p != '"' && *p != '\'') sysname[i++] = *p;
    sysname[i] = 0;
  }
  return true;
}
static void run_script(const char *script, const char *rom) { // ES'nin kendi olayindan farkli olarak animasyon bittikten sonra calisir
  pid_t p = fork();
  if (!p) {
    unsetenv("FRIENDS_SHIM");
    execl("/bin/sh", "sh", script, rom, (char *)NULL);
    _exit(1);
  }
  if (p > 0) waitpid(p, NULL, 0);
}
static void run_game_script(const char *rom) { run_script(BASE_DIR "/game-start.sh", rom); }
EXPORT int system(const char *k) {
  char rom[1024], sysname[64];
  const char *kk = k;
  if (!disabled && kk && strstr(kk, "open-account")) {
    run_deferred();
    open_account = true;
    return 0;
  } // Hesap'in oyun listesine girilmisse
  if (disabled || !window_ || !kk || !parse_rom(kk, rom, sizeof rom, sysname, sizeof sysname)) {
    if (!disabled && ne) run_deferred();
    return REAL(system)(k);
  }
  bool is_app = !strcmp(sysname, "tools") || !strcmp(sysname, "utilities"); // programs, not games: no cartridge, no play time
  bool is_tool = is_app || !strcmp(sysname, "ports") || !strcmp(sysname, "moonlight");
  char name_[600], shot[600], thumb[600], c[200];
  find_game(rom, name_, shot, thumb, 600);
  settings_load();
  warm_up(rom);
  const char *q = strstr(k, "--core=");
  if (q) {
    char o[80];
    if (sscanf(q + 7, "%79[a-zA-Z0-9_+-]", o) == 1) {
      snprintf(c, sizeof c, "/usr/lib/libretro/%s_libretro.so", o);
      warm_up(c);
    }
  }
  warm_up("/usr/bin/retroarch");
  if (!is_app) {
    REAL(SDL_GL_MakeCurrent)(window_, context_);
    theme_load();
    cartridge_play(window_, name_, sysname, *thumb ? thumb : shot);
  }
  run_deferred();
  // EmulationStation's own play time (top screen) counts sleep too: note it now, set it right after the game
  char es_sys[64];
  snprintf(es_sys, sizeof es_sys, "%s", *sysname ? sysname : strstr(rom, "/frieNDS/3ds/") ? "3dsnative" : "");
  char in[1400];
  if (!is_app && *es_sys) snprintf(in, sizeof in, "%s\n%s\n", rom, es_sys), run_sync_input("gametime-before", in);
  run_game_script(rom);
  int im = open("/tmp/frieNDS-playing", O_CREAT | O_WRONLY | O_CLOEXEC, 0644);
  if (im >= 0) close(im); // arka plandaki indirme oyun sirasinda durur
  double t0 = now_sec();
  int d = REAL(system)(k);
  unlink("/tmp/frieNDS-playing");
  run_script(BASE_DIR "/game-end.sh", rom); // bottom screen and touch back for the menu
  double s = now_sec() - t0; // CLOCK_MONOTONIC: uyku suresi sayilmaz
  if (s >= 10 && !is_app) add_playtime(rom, sysname, name_, (long)s);
  if (!is_app && *es_sys) // the same seconds as the Account screen; nothing when the game failed or was too short
    snprintf(in, sizeof in, "%s\n%s\n%ld\n", rom, es_sys, s >= 10 && d == 0 ? (long)s : 0L), run_sync_input("gametime-after", in);
  if (s >= 10 && !is_tool && get_int("ra_sync", 1)) run_sync("after-game", rom);
  return d;
}
__attribute__((constructor)) static void on_load(void) {
  char e[512] = "";
  ssize_t n = readlink("/proc/self/exe", e, sizeof e - 1);
  (void)n;
  const char *a = strrchr(e, '/');
  if (!a || strcmp(a, "/emulationstation")) {
    disabled = true;
    return;
  } // oyunlara ve kabuga dokunma
  unsetenv("LD_PRELOAD");
  setenv("FRIENDS_SHIM", "1", 1);
  mkdir(DATA_DIR, 0755);
}
