// See pad.h. On the RG DS the buttons come from InputPlumber's virtual controller (a DualSense): face buttons, shoulders,
// L2/R2 and the Anbernic key (BTN_MODE) are keys, the D-pad is the hat axis.
#include "pad.h"
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define MAXDEV 8
static int fds[MAXDEV], nfd;
static int hat_x, hat_y;
static unsigned char held[KEY_MAX / 8 + 1];
static int queue[32][2], qh, qt;
static bool grabbed;

static bool bit(const unsigned long *b, int n) { return b[n / (8 * sizeof(long))] >> (n % (8 * sizeof(long))) & 1; }
void pad_close(void) {
  for (int i = 0; i < nfd; i++) close(fds[i]);
  nfd = 0;
}
int pad_open(void) {
  pad_close();
  DIR *d = opendir("/dev/input");
  struct dirent *e;
  while (d && (e = readdir(d)) && nfd < MAXDEV) {
    if (strncmp(e->d_name, "event", 5)) continue;
    char p[300];
    snprintf(p, sizeof p, "/dev/input/%s", e->d_name);
    int fd = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) continue;
    unsigned long keys[KEY_MAX / (8 * sizeof(long)) + 1] = {0};
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) < 0 || !bit(keys, BTN_SOUTH) || !bit(keys, BTN_TL)) {
      close(fd);
      continue;
    }
    fds[nfd++] = fd;
  }
  if (d) closedir(d);
  if (grabbed)
    for (int i = 0; i < nfd; i++) ioctl(fds[i], EVIOCGRAB, 1);
  return nfd;
}
bool pad_grab(bool on) {
  bool ok = nfd > 0;
  for (int i = 0; i < nfd; i++) ok &= ioctl(fds[i], EVIOCGRAB, on ? 1 : 0) == 0;
  grabbed = on;
  return ok;
}
static void push(int code, int value) {
  if (code >= 0 && code <= KEY_MAX) {
    if (value) held[code / 8] |= 1 << (code % 8);
    else held[code / 8] &= ~(1 << (code % 8));
  }
  if ((qt + 1) % 32 == qh) return;
  queue[qt][0] = code, queue[qt][1] = value, qt = (qt + 1) % 32;
}
bool pad_held(int code) { return code >= 0 && code <= KEY_MAX && held[code / 8] >> (code % 8) & 1; }
bool pad_next(int *code, int *value) {
  struct input_event ev;
  for (int i = 0; i < nfd && (qt + 1) % 32 != qh; i++)
    while (read(fds[i], &ev, sizeof ev) == sizeof ev) {
      if (ev.type == EV_KEY) push(ev.code == BTN_DPAD_UP ? PAD_UP : ev.code == BTN_DPAD_DOWN ? PAD_DOWN : ev.code == BTN_DPAD_LEFT ? PAD_LEFT
                                  : ev.code == BTN_DPAD_RIGHT ? PAD_RIGHT : ev.code, ev.value);
      else if (ev.type == EV_ABS && ev.code == ABS_HAT0X) {
        int v = ev.value < 0 ? -1 : ev.value > 0;
        if (v != hat_x) {
          if (hat_x) push(hat_x < 0 ? PAD_LEFT : PAD_RIGHT, 0);
          if (v) push(v < 0 ? PAD_LEFT : PAD_RIGHT, 1);
          hat_x = v;
        }
      } else if (ev.type == EV_ABS && ev.code == ABS_HAT0Y) {
        int v = ev.value < 0 ? -1 : ev.value > 0;
        if (v != hat_y) {
          if (hat_y) push(hat_y < 0 ? PAD_UP : PAD_DOWN, 0);
          if (v) push(v < 0 ? PAD_UP : PAD_DOWN, 1);
          hat_y = v;
        }
      }
    }
  if (qh == qt) return false;
  *code = queue[qh][0], *value = queue[qh][1], qh = (qh + 1) % 32;
  return true;
}
