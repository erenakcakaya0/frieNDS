// frieNDS - EmulationStation'a onyuklenen yardimci kutuphane (LD_PRELOAD). Ortak bildirimler.
#pragma once
#define _GNU_SOURCE
#include <SDL2/SDL.h>
#include <SDL2/SDL_opengles2.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define BASE_DIR "/storage/.config/frieNDS"
#define DATA_DIR BASE_DIR "/data"
#define ES_DIR "/storage/.config/emulationstation"
#define REAL(name_) ((__typeof__(&name_))real_symbol(#name_))
#define CLAMP(v, a, b) ((v) < (a) ? (a) : (v) > (b) ? (b) : (v))
void *real_symbol(const char *name_);
void log_line(const char *b, ...);

// ---------- cizim (gfx.c): her panel 640x480 sanal birimdir
enum { TOP, BOTTOM };
enum { LEFT, CENTER, RIGHT };
typedef unsigned Color; // 0xRRGGBBAA
typedef struct {
  GLuint id;
  int g, y;
} Tex;
typedef struct {
  bool dark_;
  char look[8]; // light, dark, warm, night: suffix of the theme's background and cartridge pictures
  Color accent, accent_dark, draw_text, text_dim, outline, card, bg0, bg1, inset;
} Theme;
extern Theme theme;
void theme_apply(const char *look_key, const char *accent_key); // ES subset names, e.g. "koyu", "mavi"
extern const char *const LOOK_KEYS[4], *const ACCENT_KEYS[8];
extern bool single_panel;
extern float scale;
bool gfx_begin(SDL_Window *w); // ES'nin GL durumunu saklar
void gfx_end(void);            // ve geri verir
void gfx_release(void);        // dokulari siler (baglam yok olmadan once)
void update_layout(SDL_Window *w);
void panel(int p); // cizimi o panele kirpar
void panel_offset(float dx, float dy);
void clip(float x, float y, float g, float yk);
void clip_reset(void);
void flush_batch(void);
void box(float x, float y, float g, float yk, float r, Color a);
void box2(float x, float y, float g, float yk, float r, Color a, Color b, float border, Color kr);
void draw_tex(Tex d, float x, float y, float g, float yk, Color c);
void draw_tex_uv(Tex d, float x, float y, float g, float yk, float u0, float v0, float u1, float v1, Color c);
void draw_rotated(Tex d, float cx, float cy, float g, float yk, float angle, float squeeze, float ox, float oy, Color c,
                  const float *uv);
Tex tex(const char *path);    // onbellekli; yoksa id=0
Tex asset(const char *name_); // tema varliklari
void tex_forget(const char *path);
void tex_retry_missing(void); // dosyasi henuz inmemis olanlar yeniden denensin
float draw_text(float x, float y, const char *s, float size, Color c, int align_, bool bold, float max_w);
int draw_text_wrapped(float x, float y, const char *s, float size, Color c, int align_, bool bold, float g, int row_);
float text_width(const char *s, float size, bool bold);
bool panel_hit(int px, int py, int *p, float *x, float *y);
void capture_frame(void);
void draw_captured(float alfa); // tum pencere
void draw_captured_popup(void); // ES yazi penceresini ust panele tasir
int read_pixel(int p, float x, float y);
void draw_premult(Tex d, float x, float y, float w, float h, float r, float alpha);
bool render_to_file(const char *path, int w, int h, bool premult, void (*paint)(void));

// ---------- 3D avatar (avatar3d.c)
typedef struct {
  const char *key, *label;
  int count, palette, initial; // palette: -1 bicim, digerleri avatar_palette numarasi
} AvatarOption;
enum { AVATAR_OPTIONS = 16 };
extern const AvatarOption AVATAR_OPTION[AVATAR_OPTIONS];
typedef struct {
  unsigned char v[AVATAR_OPTIONS];
} AvatarLook;
typedef enum { MOVE_IDLE, MOVE_WAVE, MOVE_HOP, MOVE_CHEER } AvatarMove;
AvatarLook avatar_mine(void);
void avatar_random(void);
void avatar_code(const AvatarLook *look, char out[16]);      // "AVT-XXXXX-XXXXX"
bool avatar_from_code(const char *code, AvatarLook *look);
const Color *avatar_palette(int kind, int *n);
Color avatar_backdrop(const AvatarLook *look);
// slot: ayni anda ekranda duran her avatar icin ayri bir hedef doku (0-3)
void avatar_body(int slot, const AvatarLook *look, float x, float y, float w, float h, float yaw, AvatarMove move, double since,
                 float focus); // focus: 0 tam boy, 1 yuz
void avatar_portrait(int slot, const AvatarLook *look, float x, float y, float size);
bool avatar_save_images(void); // temanin gosterdigi avatar.png, avatar_full.png, name.png
void avatar3d_release(void); // GL nesnelerini siler
void avatar3d_forget(void);  // baglam zaten yok olduysa yalniz unutur
Color fade(Color c, float a);

// ---------- ayarlar ve metinler (ayar.c)
void settings_load(void);
const char *get_str(const char *name_, const char *fallback);
const char *player_name(void);
int get_int(const char *name_, int fallback);
void set_str(const char *name_, const char *value_);
void set_int(const char *name_, int d);
const char *T(const char *lookup);
void lang_load(void);
extern char lang_[8];
void system_get(const char *name_, char *cikti, int n); // ROCKNIX system.cfg
void system_set(const char *name_, const char *value_);
void es_setting(const char *name_, const char *fallback, char *cikti, int n);
void spawn(const char *const *argv); // arka planda, beklemeden
// display.c: brightness per screen (percent) and the volume indicator
int brightness_get(int screen);
void brightness_set(int screen, int pct);
void volume_watch_start(void);
bool volume_osd_active(void);
void volume_osd_draw(void);
void volume_osd_test(float level);
void run_sync(const char *is, const char *arg);
void run_sync_input(const char *job, const char *input); // parola gibi degerler komut satirinda gorunmesin diye stdin'den gider
bool server_ready(void); // server.conf dolu mu
typedef struct {
  char *buf;
  char ***rows_;
  int n;
  time_t mt;
  long size, ino;
  char path[256];
} Table;
bool table_refresh(Table *t, const char *path); // degistiyse true
const char *cell(Table *t, int i, int s);
void format_time(const char *seconds, char *cikti, int n); // "2 sa 15 dk"
bool find_game(const char *rom, char *name_, char *image_out, char *cover, int n);
void add_playtime(const char *rom, const char *sysname_, const char *name_, long seconds);
double now_sec(void);

// ---------- girdi ve titresim (girdi.c)
enum { K_NONE, K_UP, K_DOWN, K_LEFT, K_RIGHT, K_A, K_B, K_X, K_Y, K_START, K_SELECT, K_L, K_R };
int button_from_event(const SDL_Event *e, bool *pressed_); // ES'nin kendi tus eslemesine gore
bool button_event(int t, bool begin_, SDL_Event *e);       // ayni eslemeyle olay uretir
void bindings_load(void);
void vibrate(int ms, float guc); // guc 0..1, ayarla carpilir
void vibrate_menu(void);

// ---------- ekranlar
void kb_open(const char *title_, const char *initial_, bool hidden_, void (*done_cb)(const char *));
void kb_open_mail(const char *title_, const char *initial_, bool hidden_, void (*done_cb)(const char *)); // @ ve . olan duzen
void kb_open_es(void);
void kb_close(void);
bool kb_is_open(void);
bool kb_es_mode(void);
void kb_draw(void);
bool kb_event(const SDL_Event *e); // olayi tukettiyse true
void kb_button(int t, bool pressed_);
void kb_touch(float x, float y, int phase);
void es_push_event(const SDL_Event *e); // ES'ye verilecek olay kuyrugu
void cartridge_play(SDL_Window *w, const char *name_, const char *sysname_, const char *image_out);
void account_run(SDL_Window *w); // kapanana kadar doner
