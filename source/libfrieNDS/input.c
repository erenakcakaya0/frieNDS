#include "common.h"
#include <dirent.h>
#include <linux/input.h>
#include <sys/ioctl.h>

// ---- tus esleme: ES'nin es_input.cfg dosyasindan, yoksa SDL'nin oyun kolu tablosundan
typedef struct {
  char kind;
  int id, value_;
} Binding; // b, h, a
static struct {
  char guid[33];
  SDL_JoystickID instance;
  Binding e[13];
} pad;
static bool axis_down[16];
static int axis_button[16];
static const char *AD[] = {"", "up", "down", "left", "right", "a", "b", "x", "y", "start", "select", "pageup", "pagedown"};
static bool inverted; // Linux derlemesinde InvertButtons=true (varsayilan) iken onay "a", false iken "b"
static void bind_from_cfg(const char *guid) {
  int fd = open(ES_DIR "/es_input.cfg", O_RDONLY);
  if (fd < 0) return;
  struct stat s;
  fstat(fd, &s);
  char *b = malloc(s.st_size + 1);
  long n = read(fd, b, s.st_size);
  b[n > 0 ? n : 0] = 0;
  close(fd);
  char k[60];
  snprintf(k, sizeof k, "deviceGUID=\"%s\"", guid);
  char *p = strstr(b, k), *last_ = p ? strstr(p, "</inputConfig>") : NULL;
  if (last_) {
    *last_ = 0;
    while ((p = strstr(p, "<input "))) {
      char *z = strchr(p, '>');
      if (!z) break;
      *z = 0;
      char name_[40] = "", kind[16] = "";
      int id = 0, v = 1;
      char *q;
      if ((q = strstr(p, "name=\""))) sscanf(q, "name=\"%39[^\"]", name_);
      if ((q = strstr(p, "type=\""))) sscanf(q, "type=\"%15[^\"]", kind);
      if ((q = strstr(p, " id=\""))) id = atoi(q + 5);
      if ((q = strstr(p, "value=\""))) v = atoi(q + 7);
      for (int i = 1; i < 13; i++)
        if (!strcmp(AD[i], name_) || (i == K_L && !strcmp(name_, "leftshoulder")) ||
            (i == K_R && !strcmp(name_, "rightshoulder")))
          pad.e[i] = (Binding){*kind == 'a' ? 'a' : *kind == 'h' ? 'h' : 'b', id, v};
      p = z + 1;
    }
  }
  free(b);
}
static void bind_from_sdl(int idx) { // "a:b0,b:b1,dpup:h0.1"
  char *m = REAL(SDL_GameControllerMappingForDeviceIndex)(idx);
  if (!m) return;
  static const struct {
    const char *k;
    int t;
  } K[] = {{"dpup", K_UP},
           {"dpdown", K_DOWN},
           {"dpleft", K_LEFT},
           {"dpright", K_RIGHT},
           {"b", K_A},
           {"a", K_B},
           {"y", K_X},
           {"x", K_Y},
           {"start", K_START},
           {"back", K_SELECT},
           {"leftshoulder", K_L},
           {"rightshoulder", K_R}};
  for (int i = 0; i < 12; i++) {
    char k[24];
    snprintf(k, sizeof k, ",%s:", K[i].k);
    char *p = strstr(m, k);
    if (!p) continue;
    p += strlen(k);
    int a = 0, d = 0;
    if (*p == 'b') pad.e[K[i].t] = (Binding){'b', atoi(p + 1), 1};
    else if (sscanf(p, "h%d.%d", &a, &d) == 2) pad.e[K[i].t] = (Binding){'h', a, d};
  }
  SDL_free(m);
}
void bindings_load(void) {
  char t[8];
  es_setting("InvertButtons", "true", t, sizeof t);
  inverted = strcmp(t, "true") != 0;
  memset(&pad, 0, sizeof pad);
  pad.instance = -1;
  for (int i = 0; i < SDL_NumJoysticks(); i++) {
    SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(i), pad.guid, 33);
    pad.instance = SDL_JoystickGetDeviceInstanceID(i);
    bind_from_sdl(i);
    bind_from_cfg(pad.guid);
    if (pad.e[K_A].kind) break;
  }
}
static int swap_ab(int t) { return !inverted ? t : t == K_A ? K_B : t == K_B ? K_A : t; }
int button_from_event(const SDL_Event *e, bool *begin_) {
  static const struct {
    int s, t;
  } KBD[] = {{SDLK_UP, K_UP},    {SDLK_DOWN, K_DOWN}, {SDLK_LEFT, K_LEFT},   {SDLK_RIGHT, K_RIGHT},
             {SDLK_RETURN, K_A}, {SDLK_ESCAPE, K_B},  {SDLK_BACKSPACE, K_B}, {SDLK_F2, K_X},
             {SDLK_F3, K_Y},     {SDLK_PAGEUP, K_L},  {SDLK_PAGEDOWN, K_R}};
  *begin_ = true;
  switch (e->type) {
  case SDL_KEYDOWN:
  case SDL_KEYUP:
    *begin_ = e->type == SDL_KEYDOWN;
    if (getenv("FRIENDS_DEBUG")) {
      if (e->key.keysym.sym == SDLK_s) return K_A;
      if (e->key.keysym.sym == SDLK_v && e->type == SDL_KEYDOWN) volume_osd_test((float)(rand() % 101) / 100); // test: volume indicator
      if (e->key.keysym.sym == SDLK_a) return K_B;
    }
    for (int i = 0; i < 11; i++)
      if (KBD[i].s == e->key.keysym.sym) return KBD[i].t;
    return K_NONE;
  case SDL_JOYBUTTONDOWN:
  case SDL_JOYBUTTONUP:
    *begin_ = e->type == SDL_JOYBUTTONDOWN;
    for (int i = 1; i < 13; i++)
      if (pad.e[i].kind == 'b' && pad.e[i].id == e->jbutton.button) return swap_ab(i);
    return K_NONE;
  case SDL_JOYHATMOTION: {
    static int last_;
    if (!e->jhat.value) {
      *begin_ = false;
      return last_;
    }
    for (int i = 1; i < 13; i++)
      if (pad.e[i].kind == 'h' && pad.e[i].id == e->jhat.hat && (pad.e[i].value_ & e->jhat.value)) return last_ = i;
    return K_NONE;
  }
  case SDL_JOYAXISMOTION: {
    int x = e->jaxis.axis;
    if (x > 1) return K_NONE;
    bool b = abs(e->jaxis.value) > 20000;
    if (b == axis_down[x] || (!b && abs(e->jaxis.value) > 12000)) return K_NONE;
    axis_down[x] = b;
    if (b) axis_button[x] = x ? (e->jaxis.value < 0 ? K_UP : K_DOWN) : (e->jaxis.value < 0 ? K_LEFT : K_RIGHT);
    *begin_ = b;
    return axis_button[x];
  }
  }
  return K_NONE;
}
bool button_event(int t, bool begin_, SDL_Event *e) {
  memset(e, 0, sizeof *e);
  Binding m = pad.e[swap_ab(t)];
  Uint32 z = SDL_GetTicks();
  if (m.kind == 'b') {
    e->type = begin_ ? SDL_JOYBUTTONDOWN : SDL_JOYBUTTONUP;
    e->jbutton.timestamp = z;
    e->jbutton.which = pad.instance;
    e->jbutton.button = m.id;
    e->jbutton.state = begin_;
    return true;
  }
  if (m.kind == 'h') {
    e->type = SDL_JOYHATMOTION;
    e->jhat.timestamp = z;
    e->jhat.which = pad.instance;
    e->jhat.hat = m.id;
    e->jhat.value = begin_ ? m.value_ : 0;
    return true;
  }
  if (m.kind == 'a') {
    e->type = SDL_JOYAXISMOTION;
    e->jaxis.timestamp = z;
    e->jaxis.which = pad.instance;
    e->jaxis.axis = m.id;
    e->jaxis.value = begin_ ? m.value_ * 32000 : 0;
    return true;
  }
  static const SDL_Keycode K[] = {0, SDLK_UP, SDLK_DOWN, SDLK_LEFT, SDLK_RIGHT, SDLK_RETURN, SDLK_ESCAPE}; // kol yoksa klavye
  e->type = begin_ ? SDL_KEYDOWN : SDL_KEYUP;
  e->key.keysym.sym = t < 7 ? K[t] : 0;
  if (getenv("FRIENDS_DEBUG")) {
    if (t == K_A) e->key.keysym.sym = SDLK_s;
    if (t == K_B) e->key.keysym.sym = SDLK_a;
  }
  return true;
}

// ---- titresim: cekirdegin force feedback arayuzu (RG DS: pwm-vibrator)
static int ff_fd = -2;
static struct ff_effect effect_ = {.id = -1};
static void ff_open(void) {
  ff_fd = -1;
  int fallback_ = -1;
  const char *forced = getenv("FRIENDS_FF");
  if (forced) {
    ff_fd = open(forced, O_RDWR | O_CLOEXEC);
    return;
  }
  DIR *d = opendir("/dev/input");
  struct dirent *g;
  if (!d) return;
  while ((g = readdir(d))) {
    if (strncmp(g->d_name, "event", 5)) continue;
    char y[80], name_[80] = "";
    snprintf(y, sizeof y, "/dev/input/%s", g->d_name);
    int f = open(y, O_RDWR | O_CLOEXEC);
    if (f < 0) continue;
    unsigned char b[FF_MAX / 8 + 1] = {0};
    ioctl(f, EVIOCGBIT(EV_FF, sizeof b), b);
    ioctl(f, EVIOCGNAME(sizeof name_), name_);
    if (b[FF_RUMBLE / 8] >> (FF_RUMBLE % 8) & 1) {
      if (strstr(name_, "vibrator")) {
        if (fallback_ >= 0) close(fallback_);
        ff_fd = f;
        closedir(d);
        return;
      }
      if (fallback_ < 0) {
        fallback_ = f;
        continue;
      }
    }
    close(f);
  }
  closedir(d);
  ff_fd = fallback_;
}
void vibrate(int ms, float guc) {
  static const float S[] = {0, .45f, .7f, 1};
  float k = S[CLAMP(get_int("haptics", 2), 0, 3)] * guc;
  static double last_;
  if (k <= 0) return;
  double z = now_sec();
  if (z - last_ < .045) return;
  last_ = z;
  if (ff_fd == -2) ff_open();
  if (ff_fd < 0) return;
  effect_.type = FF_RUMBLE;
  effect_.u.rumble.strong_magnitude = effect_.u.rumble.weak_magnitude = 0xFFFF * CLAMP(k, 0.f, 1.f);
  effect_.replay.length = ms;
  effect_.replay.delay = 0;
  if (ioctl(ff_fd, EVIOCSFF, &effect_) < 0) {
    effect_.id = -1;
    if (ioctl(ff_fd, EVIOCSFF, &effect_) < 0) {
      log_line("titresim kullanilamadi");
      close(ff_fd);
      ff_fd = -1;
      return;
    }
  }
  struct input_event o = {.type = EV_FF, .code = effect_.id, .value = 1};
  if (write(ff_fd, &o, sizeof o) < 0) {
    close(ff_fd);
    ff_fd = -2;
    effect_.id = -1;
  }
}
void vibrate_menu(void) {
  if (get_int("menu_haptics", 1)) vibrate(14, .55f);
}
