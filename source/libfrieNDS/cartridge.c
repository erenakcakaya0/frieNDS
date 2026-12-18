#include "common.h"
// Oyun acilis animasyonu. Dunya: ust panel y 0-480, alt panel y 480-960 (tek panelde ikisi ust uste).
static const char *look_asset(const char *base) { // the picture for the current look (cart_warm...)
  static char b[4][64];
  static int k;
  k = (k + 1) & 3;
  snprintf(b[k], sizeof b[k], "%s_%s", base, *theme.look ? theme.look : "light");
  return b[k];
}
static float smooth(float t) {
  t = CLAMP(t, 0.f, 1.f);
  return t * t * t * (t * (6 * t - 15) + 10);
}
static float ramp(double t, float a, float b) { return CLAMP((t - a) / (b - a), 0., 1.); }
#define T_LIFT .60
#define T_DROP 0.95
#define T_SEAT 2.20
#define T_END 2.60
typedef struct {
  float x, y, size, angle, squeeze;
} Pose;
static Pose pose(double t) {
  Pose d;
  float bottom_y = single_panel ? 0 : 480, y0 = bottom_y + 247, y1 = single_panel ? 190 : 205, last_ = bottom_y + 452;
  float k = smooth(t / T_LIFT), s = sinf(M_PI * k), idle_bob = ramp(t, T_LIFT * .7, T_DROP);
  d.x = 320 - 30 * s;
  d.y = y0 + (y1 - y0) * k + 4 * sinf(5 * (t - T_LIFT)) * idle_bob * (1 - ramp(t, T_DROP, T_DROP + .25));
  d.size = 156 + (270 - 156) * k;
  d.angle = -.13f * sinf(2 * M_PI * k) * (1 - .4f * k);
  d.squeeze = 1 - .30f * s * s;
  if (t > T_DROP) {
    float u = ramp(t, T_DROP, T_SEAT), e = smooth(u), mouth_u = .68f; // agiz: kartin alt kenari yuvaya degdiginde u
    float z = smooth(ramp(u, 0, .34)) * (1 - smooth(ramp(u, .34, mouth_u))), f = 2 * M_PI * 2.1f * u;
    d.y += (last_ - y1) * e;
    d.x = 320 + 40 * sinf(f) * z;
    d.angle = -.19f * sinf(f + .9f) * z;
    d.size = 270 - 34 * e;
    d.y += 11 * smooth(ramp(t, T_SEAT - .05, T_SEAT + .03));
  }
  return d;
}
void draw_cartridge(float x, float y, float size, float angle, float squeeze, Tex cover, const char *sysname_, float a) {
  float b = size / 156;
  Tex by = asset("parts/white");
  char s[64];
  draw_rotated(asset("cartridge/shadow"), x + 5 * b, y + 8 * b, size, size, angle, squeeze, 0, 0, 0xFFFFFF00 | (int)(a * 130), NULL);
  draw_rotated(by, x, y, 118 * b, 96 * b, angle, squeeze, 0, -5 * b, fade(cover.id ? 0x20242AFF : theme.accent, a), NULL);
  if (cover.id) {
    float o = (float)cover.g / cover.y, h = 116.f / 94, uv[4] = {0, 0, 1, 1};
    if (o > h) {
      uv[0] = .5f - h / o / 2;
      uv[2] = 1 - uv[0];
    } else {
      float v = o / h;
      uv[1] = (1 - v) * .5f;
      uv[3] = uv[1] + v;
    }
    draw_rotated(cover, x, y, 116 * b, 94 * b, angle, squeeze, 0, -5 * b, 0xFFFFFF00 | (int)(a * 255), uv);
  } else {
    snprintf(s, sizeof s, "icons/%s", sysname_);
    Tex i = asset(s);
    if (!i.id) i = asset("icons/_default");
    draw_rotated(i, x, y, 76 * b, 76 * b, angle, squeeze, 0, -5 * b, 0xFFFFFF00 | (int)(a * 255), NULL);
  }
  draw_rotated(asset(look_asset("cartridge/cart")), x, y, size, size, angle, squeeze, 0, 0,
               0xFFFFFF00 | (int)(a * 255), NULL);
}

static SDL_AudioDeviceID sound_start(bool fast, Uint8 **wav) {
  char v[8], y[400];
  es_setting("EnableSounds", "true", v, sizeof v);
  if (strcmp(v, "true")) return 0;
  const char *t = getenv("FRIENDS_THEME");
  snprintf(y, sizeof y, "%s/assets/sounds/%s.wav", t ? t : "/storage/roms/themes/frieNDS", fast ? "kaset_hizli" : "kaset");
  if (REAL(SDL_InitSubSystem)(SDL_INIT_AUDIO)) return 0;
  SDL_AudioSpec s;
  Uint32 n;
  if (!SDL_LoadWAV(y, &s, wav, &n)) return 0;
  s.samples = 1024;
  s.callback = NULL;
  SDL_AudioDeviceID d = SDL_OpenAudioDevice(NULL, 0, &s, NULL, 0);
  if (d) {
    SDL_QueueAudio(d, *wav, n);
    SDL_PauseAudioDevice(d, 0);
  }
  return d;
}
void cartridge_play(SDL_Window *w, const char *name_, const char *sysname_, const char *shot) {
  int kip = get_int("launch_anim", 2);
  if (kip <= 0) return; // 2 tam, 1 hizli, 0 kapali
  float speed = kip == 1 ? 2 : 1;
  if (!gfx_begin(w)) return;
  Tex cover = tex(shot);
  asset("cartridge/slot_back");
  asset(look_asset("cartridge/slot_front"));
  text_width(name_, 25, true);
  Uint8 *wav = NULL;
  SDL_AudioDeviceID sd = sound_start(kip == 1, &wav);
  int frame_ = 0;
  double longest = 0, once = 0;
  bool buzzed = false, skip_ = false;
  float bottom_y = single_panel ? 0 : 480;
  const char *don = getenv("FRIENDS_FRAMES");
  float shake_on = get_int("shake", 1) ? 1 : 0; // FRIENDS_FRAMES: deneme icin sabit adimli kareler
  for (double t0 = now_sec(), t;; frame_++) {
    t = don ? frame_ / 60. : (now_sec() - t0) * speed;
    if (frame_ && t - once > longest) longest = t - once;
    once = t;
    if (t >= T_END || skip_) break;
    SDL_Event e;
    while (REAL(SDL_PollEvent)(&e))
      if (t > .15 &&
          (e.type == SDL_JOYBUTTONDOWN || e.type == SDL_KEYDOWN || e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_FINGERDOWN))
        skip_ = true;
    if (t >= T_SEAT && !buzzed) {
      buzzed = true;
      vibrate(34, 1);
    }
    Pose d = pose(t);
    float clean_ = smooth(ramp(t, .05, .50)),
          sar = t > T_SEAT ? shake_on * 2.2f * expf(-18 * (t - T_SEAT)) * cosf(95 * (t - T_SEAT)) : 0,
          slot_y = 92 * (1 - smooth(ramp(t, .40, .90))), fade_out = smooth(ramp(t, T_END - .26, T_END - .02));
    for (int p = single_panel ? BOTTOM : TOP; p <= BOTTOM; p++) {
      panel(p);
      panel_offset(0, sar);
      box2(-2, -6, 644, 492, 0, theme.bg0, theme.bg1, 0, 0);
    }
    if (clean_ < 1) draw_captured(1 - clean_);
    for (int p = single_panel ? BOTTOM : TOP; p <= BOTTOM; p++) { // ust ekran yazisi
      float ky = p == BOTTOM ? -bottom_y : 0;
      panel(p);
      panel_offset(0, sar);
      if (p == TOP || single_panel) {
        float a = smooth(ramp(t, .30, .70)) * (single_panel ? 1 - smooth(ramp(t, T_DROP, T_DROP + .3)) : 1),
              yy = 378 + 14 * (1 - a);
        draw_text_wrapped(320, yy, name_, 25, fade(theme.draw_text, a), CENTER, true, 560, 2);
      }
      if (p == BOTTOM) draw_tex(asset("cartridge/slot_back"), 0, 388 + slot_y, 640, 92, 0xFFFFFFFF);
      panel_offset(0, ky + sar);
      draw_cartridge(d.x, d.y, d.size, d.angle, d.squeeze, cover, sysname_, smooth(ramp(t, 0, .12)));
      panel_offset(0, sar);
      if (p == BOTTOM) {
        draw_tex(asset(look_asset("cartridge/slot_front")), 0, 388 + slot_y, 640, 93, 0xFFFFFFFF);
        float i = t > T_SEAT ? expf(-5 * (t - T_SEAT)) : 0;
        if (i > .02f) box(206, 434, 228, 3, 1.5f, fade(theme.accent, i));
      }
      panel_offset(0, 0);
      if (fade_out > 0) box(-2, -2, 644, 484, 0, (int)(fade_out * 255));
    }
    flush_batch();
    REAL(SDL_GL_SwapWindow)(w);
    if (don) {
      char y[300];
      snprintf(y, sizeof y, "%s/%04d.ppm", don, frame_);
      FILE *f = fopen(y, "w");
      extern void dump_frame(FILE *);
      dump_frame(f);
      fclose(f);
    }
  }
  if (skip_ && !buzzed) vibrate(34, 1);
  if (getenv("FRIENDS_DEBUG"))
    log_line("kaset: %d kare, en uzun %.1f ms [%s] [%s] [%s] %d", frame_, longest / speed * 1000, name_, sysname_, shot,
             cover.id);
  if (sd) {
    if (skip_) SDL_ClearQueuedAudio(sd);
    else
      for (int i = 0; i < 12 && SDL_GetQueuedAudioSize(sd) > 4096; i++) SDL_Delay(10);
    SDL_CloseAudioDevice(sd);
  }
  if (wav) SDL_FreeWAV(wav);
  REAL(SDL_QuitSubSystem)(SDL_INIT_AUDIO);
  tex_forget(shot);
  gfx_end();
}
