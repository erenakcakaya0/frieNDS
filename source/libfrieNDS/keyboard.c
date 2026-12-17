#include "common.h"
// Yalniz alt ekranda duran klavye. Iki kullanim: ES'nin yazi pencereleri (tuslar ES'ye olay olarak gider) ve Hesap ekranlari
// (kendi tamponu).
typedef struct {
  float x, y, g, yk;
  char s[12];
  int is;
} Key; // is: 0 harf, digerleri asagida
enum { KEY_CHAR, KEY_SHIFT, KEY_BACK, KEY_PAGE, KEY_ACCENT, KEY_SPACE, KEY_OK, KEY_CANCEL };
static Key keys_[64];
static int nt, focus_, page, shift, pressed_ = -1;
static bool open_, es_mode, hidden_, latin_, mail_;
static double repeat_button, repeat_at;
static char title_[128], buffer_[256];
static void (*done_cb)(const char *);
static const struct {
  const char *d, *s[3];
} LAYOUTS[] = {{"tr", {"qwertyuıopğü", "asdfghjklşi", "zxcvbnmöç."}}, {"de", {"qwertzuiopü", "asdfghjklöä", "yxcvbnmß."}},
               {"fr", {"azertyuiop", "qsdfghjklm", "wxcvbnéèçà"}},    {"es", {"qwertyuiop", "asdfghjklñ", "zxcvbnmáé."}},
               {"it", {"qwertyuiopè", "asdfghjklòà", "zxcvbnmùì."}},  {"pt", {"qwertyuiop", "asdfghjklç", "zxcvbnmãé."}},
               {"pl", {"qwertyuiopó", "asdfghjkląę", "zxcvbnmłżś"}},  {"ru", {"йцукенгшщзхъ", "фывапролджэ", "ячсмитьбюё"}},
               {"en", {"qwertyuiop", "asdfghjkl", "zxcvbnm.@"}}};
static const char *SYMBOLS[3] = {"@#$%&*()-_", "!?:;'\"/\\|~", "[]{}<>=+^`"},
                  *ACCENTS[2][3] = {{"áàâäãåæçćč", "éèêëęíìîïı", "ñńóòôöõøœß"}, {"úùûüýÿžźżš", "ğşłđþð¿¡«»", "€£¥§°·…–—’"}};
static int next_char(const char **s, char *c) {
  int n = 0;
  if (!**s) return 0;
  do c[n++] = *(*s)++;
  while ((**s & 0xC0) == 0x80);
  c[n] = 0;
  return n;
}
static void to_upper(const char *s, char *c) { // Turkce i/ı ve Latin-1, Latin genisletilmis, Kiril
  unsigned char a = s[0], b = s[1];
  strcpy(c, s);
  if (!b) {
    if (a == 'i' && !strcmp(lang_, "tr")) strcpy(c, "İ");
    else if (a >= 'a' && a <= 'z') *c = a - 32;
    return;
  }
  unsigned k = (a & 31) << 6 | (b & 63);
  if (a >= 0xE0) return;
  unsigned y = k;
  if (k == 0x131) {
    strcpy(c, "I");
    return;
  }
  if (k >= 0xE0 && k <= 0xFE && k != 0xF7) y = k - 32;
  else if (k == 0xFF) y = 0x178;
  else if ((k >= 0x139 && k <= 0x148) || (k >= 0x179 && k <= 0x17E)) y = k & 1 ? k : k - 1;
  else if (k >= 0x100 && k <= 0x177) y = k & ~1u;
  else if (k >= 0x430 && k <= 0x44F) y = k - 32;
  else if (k >= 0x450 && k <= 0x45F) y = k - 80;
  c[0] = 0xC0 | y >> 6;
  c[1] = 0x80 | (y & 63);
  c[2] = 0;
}
#define KEY_H 70
#define KEYS_Y 88
static void add_key(float x, float y, float g, const char *s, int is) {
  Key *t = &keys_[nt++];
  *t = (Key){x, y, g, KEY_H - 8, "", is};
  snprintf(t->s, sizeof t->s, "%s", s);
}
static void add_row(const char *s, float y, float border) {
  char c[8];
  const char *p = s;
  int n = 0;
  while (next_char(&p, c)) n++;
  float k = fminf(60, (640 - 16 - 2 * border) / n), x = 320 - n * k / 2;
  while (next_char(&s, c)) {
    add_key(x + 3, y, k - 6, c, KEY_CHAR);
    x += k;
  }
}
static void build_keys(void) {
  int old_kind = nt ? keys_[focus_].is : KEY_CHAR;
  float ex = nt ? keys_[focus_].x + keys_[focus_].g / 2 : 0, ey = nt ? keys_[focus_].y : 0;
  bool initial_ = !nt;
  nt = 0;
  const char *const *s = LAYOUTS[8].s;
  if (page == 0) {
    if (!mail_ && (strcmp(lang_, "ru") || latin_))
      for (int i = 0; i < 8; i++)
        if (!strcmp(LAYOUTS[i].d, lang_)) s = LAYOUTS[i].s;
  } else s = page == 1 ? SYMBOLS : ACCENTS[page - 2];
  add_row("1234567890", KEYS_Y, 0);
  add_row(s[0], KEYS_Y + KEY_H, 0);
  add_row(s[1], KEYS_Y + 2 * KEY_H, 0);
  add_row(s[2], KEYS_Y + 3 * KEY_H, 62);
  add_key(11, KEYS_Y + 3 * KEY_H, 56, "", KEY_SHIFT);
  add_key(573, KEYS_Y + 3 * KEY_H, 56, "", KEY_BACK);
  float y = KEYS_Y + 4 * KEY_H + 4;
  add_key(11, y, 92, page == 1 ? "abc" : "#+=", KEY_PAGE);
  add_key(109, y, 72, !strcmp(lang_, "ru") ? (latin_ ? "ABC" : "АБВ") : page > 1 ? "abc" : "àéñ", KEY_ACCENT);
  add_key(187, y, 226, "", KEY_SPACE);
  add_key(419, y, 92, "", KEY_CANCEL);
  add_key(517, y, 112, "", KEY_OK);
  float en = 1e9;
  for (int i = 0; i < nt; i++) {
    float m = initial_
                  ? fabsf(keys_[i].x - 290) + fabsf(keys_[i].y - (KEYS_Y + 2 * KEY_H))
                  : fabsf(keys_[i].x + keys_[i].g / 2 - ex) + fabsf(keys_[i].y - ey) * 3 + (keys_[i].is == old_kind ? 0 : 40);
    if (m < en) {
      en = m;
      focus_ = i;
    }
  }
}
bool kb_is_open(void) { return open_; }
bool kb_es_mode(void) { return open_ && es_mode; }
static void kb_reset(void) {
  open_ = true;
  nt = 0;
  page = shift = 0;
  pressed_ = -1;
  latin_ = es_mode;
  settings_load();
  build_keys();
}
static double opened;
void kb_open(const char *b, const char *initial_, bool g, void (*f)(const char *)) {
  SDL_EventState(SDL_TEXTINPUT, SDL_ENABLE); // takili USB klavye de yazabilsin
  opened = now_sec();
  es_mode = mail_ = false;
  hidden_ = g;
  done_cb = f;
  snprintf(title_, sizeof title_, "%s", b);
  snprintf(buffer_, sizeof buffer_, "%s", initial_);
  kb_reset();
}
void kb_open_mail(const char *b, const char *initial_, bool g, void (*f)(const char *)) {
  kb_open(b, initial_, g, f);
  mail_ = true;
  nt = 0;
  build_keys();
}
void kb_open_es(void) {
  es_mode = true;
  mail_ = false;
  kb_reset();
}
void kb_close(void) { open_ = false; }
static void es_tap(int t) {
  SDL_Event e;
  button_event(t, true, &e);
  es_push_event(&e);
  button_event(t, false, &e);
  es_push_event(&e);
}
static void send_text(const char *s) {
  if (es_mode) {
    SDL_Event e = {0};
    if (*s == '\b') {
      e.type = SDL_KEYDOWN;
      e.key.keysym.sym = SDLK_BACKSPACE;
      es_push_event(&e);
      e.type = SDL_KEYUP;
    } else {
      e.type = SDL_TEXTINPUT;
      snprintf(e.text.text, sizeof e.text.text, "%s", s);
    }
    es_push_event(&e);
    return;
  }
  int n = strlen(buffer_);
  if (*s == '\b') {
    if (n) {
      do n--;
      while (n && (buffer_[n] & 0xC0) == 0x80);
      buffer_[n] = 0;
    }
  } else if (n + strlen(s) < 200) strcat(buffer_, s);
}
static void finish_(bool tamam) {
  open_ = false;
  if (es_mode) {
    if (tamam) {
      es_tap(K_DOWN);
      es_tap(K_A);
    } else {
      es_tap(K_DOWN);
      es_tap(K_B);
    }
    return;
  } // asagi: yazi alanindan cikar, OK dugmesine iner
  if (tamam && done_cb) done_cb(buffer_);
}
static void activate(int i) {
  Key *t = &keys_[i];
  char c[8];
  vibrate(13, .6f);
  switch (t->is) {
  case KEY_CHAR:
    if (shift) to_upper(t->s, c);
    else strcpy(c, t->s);
    send_text(c);
    if (shift == 1) shift = 0;
    break;
  case KEY_SHIFT: shift = (shift + 1) % 3; break;
  case KEY_BACK: send_text("\b"); break;
  case KEY_SPACE: send_text(" "); break;
  case KEY_PAGE:
    page = page == 1 ? 0 : 1;
    build_keys();
    break;
  case KEY_ACCENT:
    if (!strcmp(lang_, "ru")) {
      latin_ = !latin_;
      page = 0;
    } else page = page == 2 ? 3 : page == 3 ? 0 : 2;
    build_keys();
    break;
  case KEY_OK: finish_(true); break;
  case KEY_CANCEL: finish_(false); break;
  }
}
static void move_focus(int dx, int dy) {
  Key *a = &keys_[focus_];
  float ax = a->x + a->g / 2, en = 1e9;
  int s = focus_;
  for (int kind = 0; kind < 2 && s == focus_; kind++)
    for (int i = 0; i < nt; i++) {
      if (i == focus_) continue;
      Key *b = &keys_[i];
      float m, ex = b->x + b->g / 2 - ax, ey = b->y - a->y;
      if (dx) {
        if (fabsf(ey) > 10) continue;
        m = ex * dx;
        if (kind) m += 2000;
        if (m <= 0) continue;
      } else {
        float k = ey * dy;
        if (kind) k += 2000;
        if (k < 10 || (kind && fabsf(ey) < 10)) continue;
        m = k * 10 + fmaxf(0, fabsf(ex) - b->g / 2);
      }
      if (m < en) {
        en = m;
        s = i;
      }
    }
  focus_ = s;
  vibrate_menu();
}
void kb_button(int t, bool b) {
  static int held;
  if (!b) {
    if (t == held) repeat_at = 0;
    return;
  }
  held = t;
  if (t == K_A || (t >= K_UP && t <= K_RIGHT) || t == K_B) {
    repeat_at = now_sec() + .38;
    repeat_button = t;
  }
  switch (t) {
  case K_UP: move_focus(0, -1); break;
  case K_DOWN: move_focus(0, 1); break;
  case K_LEFT: move_focus(-1, 0); break;
  case K_RIGHT: move_focus(1, 0); break;
  case K_A:
    activate(focus_);
    if (open_ && keys_[focus_].is != KEY_CHAR && keys_[focus_].is != KEY_BACK) repeat_at = 0;
    break;
  case K_B:
    vibrate(13, .6f);
    send_text("\b");
    break;
  case K_X:
    vibrate(13, .6f);
    send_text(" ");
    break;
  case K_Y:
    shift = (shift + 1) % 3;
    vibrate(13, .6f);
    break;
  case K_L:
    page = (page + 3) % 4;
    build_keys();
    break;
  case K_R:
    page = (page + 1) % 4;
    build_keys();
    break;
  case K_START: finish_(true); break;
  case K_SELECT: finish_(false); break;
  }
}
void kb_touch(float x, float y, int phase) { // 0 bas, 1 surukle, 2 birak
  int b = -1;
  float en = 34;
  for (int i = 0; i < nt; i++) {
    float dx = fmaxf(fmaxf(keys_[i].x - x, x - keys_[i].x - keys_[i].g), 0),
          dy = fmaxf(fmaxf(keys_[i].y - y, y - keys_[i].y - keys_[i].yk), 0);
    if (dx + dy < en) {
      en = dx + dy;
      b = i;
    }
  }
  if (phase < 2) {
    if (b >= 0 && b != pressed_) {
      focus_ = b;
      if (phase == 0 && keys_[b].is == KEY_BACK) {
        activate(b);
        repeat_at = now_sec() + .4;
        repeat_button = K_B;
      }
    }
    pressed_ = b;
    return;
  }
  repeat_at = 0;
  pressed_ = -1;
  if (b >= 0 && keys_[b].is != KEY_BACK) activate(b);
}
bool kb_event(const SDL_Event *e) {
  int p;
  float x, y;
  bool b;
  if (e->type == SDL_FINGERDOWN || e->type == SDL_FINGERUP || e->type == SDL_FINGERMOTION)
    return true; // SDL dokunmayi fareye de cevirir
  if (e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP) {
    if (panel_hit(e->button.x, e->button.y, &p, &x, &y) && p == BOTTOM) kb_touch(x, y, e->type == SDL_MOUSEBUTTONUP ? 2 : 0);
    else pressed_ = -1;
    return true;
  }
  if (e->type == SDL_MOUSEMOTION) {
    if (e->motion.state && pressed_ >= 0 && panel_hit(e->motion.x, e->motion.y, &p, &x, &y) && p == BOTTOM) kb_touch(x, y, 1);
    return true;
  }
  if (e->type == SDL_TEXTINPUT && now_sec() - opened < .08) return true; // klavyeyi acan tusun kendi harfi
  if (e->type == SDL_TEXTINPUT) {
    send_text(e->text.text);
    return true;
  } // takili gercek klavye
  if (e->type == SDL_KEYDOWN && e->key.keysym.sym == SDLK_BACKSPACE) {
    send_text("\b");
    return true;
  }
  if (e->type == SDL_KEYDOWN && e->key.keysym.sym == SDLK_RETURN) {
    finish_(true);
    return true;
  }
  if (e->type == SDL_KEYDOWN && e->key.keysym.sym == SDLK_ESCAPE) {
    finish_(false);
    return true;
  }
  if (e->type == SDL_KEYDOWN && e->key.keysym.sym >= 32 && e->key.keysym.sym < 127)
    return true; // harfler SDL_TEXTINPUT olarak gelir
  if (e->type == SDL_KEYDOWN || e->type == SDL_KEYUP || e->type == SDL_JOYBUTTONDOWN || e->type == SDL_JOYBUTTONUP ||
      e->type == SDL_JOYHATMOTION || e->type == SDL_JOYAXISMOTION) {
    if (e->type == SDL_KEYDOWN && e->key.repeat) return true;
    int t = button_from_event(e, &b);
    if (t) kb_button(t, b);
    return true;
  }
  return false;
}
void kb_draw(void) {
  if (repeat_at && now_sec() > repeat_at) {
    repeat_at = now_sec() + .06;
    int t = repeat_button;
    if (t == K_B) send_text("\b");
    else if (t == K_A) {
      if (keys_[focus_].is == KEY_CHAR || keys_[focus_].is == KEY_BACK) activate(focus_);
    } else move_focus(t == K_RIGHT ? 1 : t == K_LEFT ? -1 : 0, t == K_DOWN ? 1 : t == K_UP ? -1 : 0);
    if (!open_) return;
  }
  panel(BOTTOM);
  box2(-2, -2, 644, 484, 0, theme.bg0, theme.bg1, 0, 0);
  if (es_mode && !single_panel) {
    draw_text(24, 44, T("kb_title"), 22, theme.draw_text, LEFT, true, 400);
  } else if (es_mode) draw_captured_popup();
  if (!es_mode && single_panel) {
    box2(16, 18, 608, 54, 12, theme.card, theme.card, 2, theme.accent);
  }
  if (!es_mode && single_panel) {
    char g[260];
    snprintf(g, sizeof g, "%s", buffer_);
    if (hidden_) {
      for (char *c = g; *c; c++) *c = '*';
    }
    draw_text(30, 45, *g ? g : title_, 20, *g ? theme.draw_text : theme.text_dim, LEFT, false, 580);
  }
  if (!single_panel) {
    const char *ip = T("kb_hint");
    draw_text(es_mode ? 616 : 320, 46, ip, 15, theme.text_dim, es_mode ? RIGHT : CENTER, false, es_mode ? 400 : 600);
  }
  for (int i = 0; i < nt; i++) {
    Key *t = &keys_[i];
    bool s = i == focus_, b = i == pressed_, oz = t->is != KEY_CHAR && t->is != KEY_SPACE;
    float o = b ? 2 : 0;
    char c[12];
    Color z = t->is == KEY_OK ? theme.accent : oz ? theme.inset : theme.card;
    if (t->is == KEY_SHIFT && shift) z = theme.accent;
    bool lit = (t->is == KEY_OK) || (t->is == KEY_SHIFT && shift);
    box(t->x, t->y + 2, t->g, t->yk, 9, theme.dark_ ? 0x00000055 : 0x3A455533);
    box2(t->x, t->y + o, t->g, t->yk, 9, z, z, 1, theme.outline);
    if (b) box(t->x, t->y + o, t->g, t->yk, 9, fade(theme.accent, .3f));
    if (s) box2(t->x - 2, t->y - 2 + o, t->g + 4, t->yk + 4, 11, 0, 0, 3.5f, theme.dark_ ? 0xFFFFFFFF : theme.accent_dark);
    float mx = t->x + t->g / 2, my = t->y + t->yk / 2 + o;
    Color yr = lit ? 0xFFFFFFFF : theme.draw_text;
    if (t->is == KEY_CHAR) {
      if (shift) to_upper(t->s, c);
      else strcpy(c, t->s);
      draw_text(mx, my, c, 25, yr, CENTER, true, 0);
    } else if (t->is == KEY_SHIFT) {
      draw_rotated(asset("parts/arrow_up"), mx, my, 26, 26, 0, 1, 0, 0, yr, NULL);
      if (shift == 2) box(mx - 8, my + 13, 16, 3, 1, yr);
    } else if (t->is == KEY_BACK) draw_rotated(asset("parts/delete"), mx, my, 30, 30, 0, 1, 0, 0, yr, NULL);
    else if (t->is == KEY_SPACE) box(t->x + 60, my + 4, t->g - 120, 3, 1.5f, theme.text_dim);
    else draw_text(mx, my, t->is == KEY_OK ? T("ok") : t->is == KEY_CANCEL ? T("cancel") : t->s, 17, yr, CENTER, true, t->g - 8);
  }
  if (single_panel) return;
  panel(TOP);
  if (es_mode) {
    box2(-2, -2, 644, 484, 0, theme.bg0, theme.bg1, 0, 0);
    draw_captured_popup();
  } else {
    box2(-2, -2, 644, 484, 0, theme.bg0, theme.bg1, 0, 0);
    draw_text_wrapped(320, 140, title_, 25, theme.draw_text, CENTER, true, 560, 2);
    box2(50, 214, 540, 62, 14, theme.card, theme.card, 2.5f, theme.accent);
    char g[260];
    snprintf(g, sizeof g, "%s", buffer_);
    if (hidden_) {
      int n = 0;
      for (const char *c = buffer_; *c; c++)
        if ((*c & 0xC0) != 0x80) g[n++] = '*';
      g[n] = 0;
    }
    const char *q = g;
    while (*q && text_width(q, 24, false) > 490) {
      do q++;
      while ((*q & 0xC0) == 0x80);
    }
    float w = draw_text(70, 245, q, 24, theme.draw_text, LEFT, false, 0);
    if (fmod(now_sec(), 1) < .55) box(72 + w, 230, 2.5f, 30, 1, theme.accent);
  }
}
