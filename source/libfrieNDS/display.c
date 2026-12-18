// frieNDS: brightness of each screen, and the volume indicator shown when the volume keys are pressed.
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "common.h"

// ---- brightness: brightness.sh (run at every start) writes which backlight belongs to which screen
static char bl_[2][160];
static double bl_read_at = -100;
static void backlights(void) {
  if (now_sec() - bl_read_at < 5) return;
  bl_read_at = now_sec();
  bl_[0][0] = bl_[1][0] = 0;
  FILE *f = fopen(BASE_DIR "/data/backlights.tsv", "r");
  char l[200];
  while (f && fgets(l, sizeof l, f)) {
    l[strcspn(l, "\n")] = 0;
    if (!strncmp(l, "top=", 4)) snprintf(bl_[TOP], sizeof bl_[TOP], "%s", l + 4);
    if (!strncmp(l, "bottom=", 7)) snprintf(bl_[BOTTOM], sizeof bl_[BOTTOM], "%s", l + 7);
  }
  if (f) fclose(f);
  if (*bl_[TOP] && *bl_[BOTTOM]) return;
  // not written yet: the first two backlights, in name order
  struct dirent **n;
  int c = scandir("/sys/class/backlight", &n, NULL, alphasort), k = 0;
  for (int i = 0; i < c; i++) {
    if (n[i]->d_name[0] != '.' && k < 2) snprintf(bl_[k++], sizeof bl_[0], "/sys/class/backlight/%s", n[i]->d_name);
    free(n[i]);
  }
  if (c > 0) free(n);
  if (k == 1) snprintf(bl_[1], sizeof bl_[1], "%s", bl_[0]);
}
static int read_num(const char *dir, const char *file) {
  char p[220];
  snprintf(p, sizeof p, "%s/%s", dir, file);
  FILE *f = fopen(p, "r");
  int v = -1;
  if (f) {
    if (fscanf(f, "%d", &v) != 1) v = -1;
    fclose(f);
  }
  return v;
}
int brightness_get(int screen) {
  backlights();
  int v = read_num(bl_[screen], "brightness"), m = read_num(bl_[screen], "max_brightness");
  if (v < 0 || m <= 0) return get_int(screen == TOP ? "bright_top" : "bright_bottom", 100);
  return CLAMP((int)lroundf(v * 100.f / m), 0, 100);
}
void brightness_set(int screen, int pct) {
  backlights();
  pct = CLAMP(pct, 5, 100);
  set_int(screen == TOP ? "bright_top" : "bright_bottom", pct);
  int m = read_num(bl_[screen], "max_brightness");
  if (m <= 0) return;
  char p[220];
  snprintf(p, sizeof p, "%s/brightness", bl_[screen]);
  FILE *f = fopen(p, "w");
  if (f) {
    int v = (int)lroundf(m * pct / 100.f);
    fprintf(f, "%d\n", v < 1 ? 1 : v);
    fclose(f);
  }
}

// ---- volume indicator
static volatile double osd_at = -100;   // when the volume last changed
static volatile float osd_level = 0;    // 0..1
static volatile bool osd_muted;
static float shown_level = -1;

static void read_volume(void) {
  FILE *p = popen("wpctl get-volume @DEFAULT_AUDIO_SINK@ 2>/dev/null || amixer -M sget Master 2>/dev/null", "r");
  if (!p) return;
  char l[256];
  float v = -1;
  bool muted = false;
  while (fgets(l, sizeof l, p)) {
    float x;
    char *b;
    if (sscanf(l, "Volume: %f", &x) == 1) v = x;
    else if ((b = strchr(l, '[')) && sscanf(b, "[%f%%]", &x) == 1 && v < 0) v = x / 100;
    if (strstr(l, "MUTED") || strstr(l, "[off]")) muted = true;
  }
  pclose(p);
  if (v < 0) return;
  osd_level = CLAMP(v, 0.f, 1.f);
  osd_muted = muted;
  osd_at = now_sec();
}

// the volume keys go to the system (it changes the volume); this only watches them, without taking them
static void *volume_thread(void *x) {
  (void)x;
  struct pollfd fds[16];
  int n = 0;
  DIR *d = opendir("/dev/input");
  struct dirent *e;
  while (d && (e = readdir(d)) && n < 16) {
    if (strncmp(e->d_name, "event", 5)) continue;
    char p[64];
    snprintf(p, sizeof p, "/dev/input/%s", e->d_name);
    int fd = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) continue;
    unsigned long keys[KEY_MAX / (8 * sizeof(long)) + 1] = {0};
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) < 0 ||
        !(keys[KEY_VOLUMEUP / (8 * sizeof(long))] & (1UL << KEY_VOLUMEUP % (8 * sizeof(long))))) {
      close(fd);
      continue;
    }
    fds[n++] = (struct pollfd){fd, POLLIN, 0};
  }
  if (d) closedir(d);
  if (!n) return NULL;
  double due = 0;
  for (;;) {
    int r = poll(fds, n, due ? 60 : -1);
    if (r > 0)
      for (int i = 0; i < n; i++) {
        struct input_event ev;
        while (read(fds[i].fd, &ev, sizeof ev) == sizeof ev)
          if (ev.type == EV_KEY && (ev.code == KEY_VOLUMEUP || ev.code == KEY_VOLUMEDOWN || ev.code == KEY_MUTE) && ev.value)
            due = now_sec() + .07; // let the system change it first
      }
    if (due && now_sec() >= due) due = 0, read_volume();
  }
  return NULL;
}
void volume_watch_start(void) {
  static bool started;
  if (started || getenv("FRIENDS_NO_VOLUME")) return;
  started = true;
  pthread_t t;
  if (!pthread_create(&t, NULL, volume_thread, NULL)) pthread_detach(t);
}
bool volume_osd_active(void) { return now_sec() - osd_at < 2.0; }
void volume_osd_test(float level) { osd_level = level, osd_muted = false, osd_at = now_sec(); } // debug key, see hooks.c

static float ease_out(float t) { return 1 - (1 - t) * (1 - t) * (1 - t); }
// a pill that slides down from the top of the top screen: speaker, ten bars filling to the level
void volume_osd_draw(void) {
  double t = now_sec() - osd_at;
  if (t >= 2.0) {
    shown_level = -1;
    return;
  }
  float in = ease_out(CLAMP((float)t / .22f, 0.f, 1.f)), out = t > 1.6 ? ease_out(CLAMP((float)(t - 1.6) / .4f, 0.f, 1.f)) : 0;
  float a = in * (1 - out), y = -64 + (64 + 52) * in - 30 * out;
  if (shown_level < 0) shown_level = osd_level;
  shown_level += (osd_level - shown_level) * .25f; // the bars run to the new level
  panel(TOP);
  float w = 340, h = 58, x = 320 - w / 2;
  box(x, y + 4, w, h, h / 2, fade(0x0000004C, a));
  box2(x, y, w, h, h / 2, fade(theme.card, a), fade(theme.card, a), 2, fade(theme.outline, a));
  // speaker
  Color ic = fade(osd_muted ? theme.text_dim : theme.draw_text, a);
  float sx = x + 26, sy = y + h / 2;
  box(sx, sy - 6, 9, 12, 2, ic);
  for (int i = 0; i < 6; i++) box(sx + 8 + i * 2, sy - 6 - i * 1.6f, 2.4f, 12 + i * 3.2f, 1, ic);
  if (osd_muted) {
    draw_rotated(asset("parts/white"), sx + 30, sy, 18, 3, M_PI / 4, 1, 0, 0, fade(0xD93A3AFF, a), NULL);
    draw_rotated(asset("parts/white"), sx + 30, sy, 18, 3, -M_PI / 4, 1, 0, 0, fade(0xD93A3AFF, a), NULL);
  } else
    for (int i = 0; i < 2; i++)
      box(sx + 27 + i * 7, sy - 5 - i * 5, 3, 10 + i * 10, 1.5f, fade(ic, shown_level > (i ? .5f : .01f) ? 1 : .3f));
  // bars
  float bx = x + 82, bw = 18, gap = 6;
  for (int i = 0; i < 10; i++) {
    float f = CLAMP(shown_level * 10 - i, 0.f, 1.f), bh = 14 + i * 2.2f, cx = bx + i * (bw + gap);
    box(cx, sy + 13 - bh, bw, bh, 4, fade(theme.inset, a));
    if (f > 0 && !osd_muted) box(cx, sy + 13 - bh * f, bw, bh * f, 4, fade(theme.accent, a)); // the last bar grows from the bottom
  }
}
