#define _GNU_SOURCE
// frieNDS music: the player that keeps running in the background (frieNDS-music --daemon).
// One process owns the sound: the app and the in-game panel only send it commands over a local socket.
// With "Play in the background" on it also listens for Anbernic key + R3 and opens the panel over the running game.
#include <SDL2/SDL.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "../companion/pad.h"
#include "decode.h"
#include "music.h"
#include "tags.h"

// Background play and the in-game panel are not finished yet ("coming soon" in the app): until then the music stops
// with the app and Anbernic + R3 does nothing. 1 turns them on again.
#define BACKGROUND_READY 0
#define RING 16384 // frames of stereo float at the device rate (~0.34 s at 48 kHz)
#define MAXQ 4000

static struct {
  SDL_mutex *lock;     // the ring, marks and play state (the sound callback takes only this one)
  SDL_mutex *dec_lock; // the decoder and the queue (opening a file can take a while: the sound keeps going meanwhile)
  SDL_AudioDeviceID dev;
  int rate;
  // queue
  char *queue[MAXQ];
  int count, order[MAXQ], cur; // cur: position in order[]
  bool shuffle;
  int repeat; // 0 off, 1 all, 2 one
  int volume; // 0-100
  bool background;
  // playback
  int state; // 0 stopped, 1 playing, 2 paused
  Decoder *dec;
  SDL_AudioStream *conv;
  int dec_pos; // position in order[] of the track being decoded (may run ahead of cur near the end of a track)
  bool dec_end;
  float ring[RING * 2];
  long long wr, rd; // frames written / read in total
  struct {
    long long at;
    int pos;
    double len;
    Tags tags;
  } marks[4]; // tracks that start inside the ring
  int nmarks;
  long long track_start; // rd value where the current track started (for its position)
  double seek_base, length;
  Tags tags;
  float levels[16];
  char error[160];
  double last_client;
  pid_t overlay;
  bool quit;
} P;

static double now(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec + t.tv_nsec / 1e9;
}
static const char *dir_(void) { return getenv("FRIENDS_DIR") ? getenv("FRIENDS_DIR") : "/storage/.config/frieNDS"; }
static int track_at(int pos) { return pos >= 0 && pos < P.count ? P.order[pos] : -1; }

// ---------------------------------------------------------------- saved state (queue, position, options)
static void save_state(void) {
  char p[400], t[420];
  snprintf(p, sizeof p, "%s/music.tsv", dir_());
  snprintf(t, sizeof t, "%s.new", p);
  FILE *f = fopen(t, "w");
  if (!f) return;
  double pos = P.seek_base + (P.rate ? (double)(P.rd - P.track_start) / P.rate : 0);
  fprintf(f, "cur\t%d\npos\t%.1f\nshuffle\t%d\nrepeat\t%d\nvolume\t%d\nbackground\t%d\n", track_at(P.cur), pos, P.shuffle, P.repeat,
          P.volume, P.background);
  for (int i = 0; i < P.count; i++) fprintf(f, "track\t%s\n", P.queue[i]);
  fclose(f);
  rename(t, p);
}
static void shuffle_order(int first) {
  for (int i = 0; i < P.count; i++) P.order[i] = i;
  if (!P.shuffle) return;
  for (int i = P.count - 1; i > 0; i--) {
    int j = rand() % (i + 1), x = P.order[i];
    P.order[i] = P.order[j], P.order[j] = x;
  }
  for (int i = 0; i < P.count; i++) // the given track first
    if (P.order[i] == first) {
      P.order[i] = P.order[0], P.order[0] = first;
      break;
    }
}
static int pos_of(int track) {
  for (int i = 0; i < P.count; i++)
    if (P.order[i] == track) return i;
  return 0;
}
static void load_state(void) {
  char p[400], l[1200];
  snprintf(p, sizeof p, "%s/music.tsv", dir_());
  FILE *f = fopen(p, "r");
  P.volume = 80, P.repeat = 1;
  if (!f) return;
  int cur = 0;
  double pos = 0;
  while (fgets(l, sizeof l, f)) {
    l[strcspn(l, "\n")] = 0;
    char *v = strchr(l, '\t');
    if (!v) continue;
    *v++ = 0;
    if (!strcmp(l, "track") && P.count < MAXQ) P.queue[P.count++] = strdup(v);
    else if (!strcmp(l, "cur")) cur = atoi(v);
    else if (!strcmp(l, "pos")) pos = atof(v);
    else if (!strcmp(l, "shuffle")) P.shuffle = atoi(v);
    else if (!strcmp(l, "repeat")) P.repeat = atoi(v);
    else if (!strcmp(l, "volume")) P.volume = atoi(v);
    else if (!strcmp(l, "background")) P.background = BACKGROUND_READY && atoi(v);
  }
  fclose(f);
  shuffle_order(cur);
  P.cur = pos_of(cur);
  P.seek_base = pos; // used when "play" opens the saved track
}

// ---------------------------------------------------------------- decoding (called with the lock held)
static void cover_stem(char *o, int cap, int n) { snprintf(o, cap, "/tmp/frieNDS-music-cover%d", n & 3); }
static bool open_track(int pos, double at, Tags *tags) {
  static int covers;
  if (P.dec) dec_close(P.dec), P.dec = NULL;
  if (P.conv) SDL_FreeAudioStream(P.conv), P.conv = NULL;
  for (int tries = 0; tries < P.count && tries < 50; tries++, pos++) { // a file that cannot be played is skipped
    if (pos >= P.count) {
      if (P.repeat != 1) return false;
      pos = 0;
    }
    const char *path = P.queue[track_at(pos)];
    Decoder *d = dec_open(path);
    if (!d) continue;
    if (at > 0) dec_seek(d, at);
    P.dec = d, P.dec_pos = pos, P.dec_end = false;
    P.conv = SDL_NewAudioStream(AUDIO_F32, dec_channels(d), dec_rate(d), AUDIO_F32, 2, P.rate);
    char stem[64];
    cover_stem(stem, sizeof stem, covers++);
    tags_read(path, tags, stem);
    return true;
  }
  return false;
}
static double track_length(void) { return P.dec ? dec_length(P.dec) : 0; }
// start a track now (skip, jump, seek): the ring is emptied
static void start(int pos, double at) {
  P.wr = P.rd = 0, P.nmarks = 0, P.track_start = 0, P.seek_base = at;
  if (P.count == 0 || !open_track(pos, at, &P.tags)) {
    P.state = 0;
    if (P.count) snprintf(P.error, sizeof P.error, "cannot play");
    return;
  }
  P.cur = P.dec_pos, P.length = track_length(), *P.error = 0;
  P.state = 1;
}
static int next_pos(int pos) {
  if (P.repeat == 2) return pos;
  return pos + 1;
}

static int decode_thread(void *u) {
  (void)u;
  static float in[8192], out[8192 * 2];
  while (!P.quit) {
    SDL_LockMutex(P.dec_lock);
    SDL_LockMutex(P.lock);
    bool need = P.state == 1 && P.dec && RING - (P.wr - P.rd) >= 8192 && P.nmarks < 4;
    SDL_UnlockMutex(P.lock);
    if (need) {
      int ch = dec_channels(P.dec), n = dec_read(P.dec, in, 8192 / ch < 2048 ? 8192 / ch : 2048);
      if (n > 0) SDL_AudioStreamPut(P.conv, in, n * ch * sizeof(float));
      else SDL_AudioStreamFlush(P.conv);
      int got = SDL_AudioStreamGet(P.conv, out, sizeof out) / (2 * sizeof(float));
      SDL_LockMutex(P.lock);
      for (int i = 0; i < got; i++) {
        long long w = (P.wr + i) % RING;
        P.ring[w * 2] = out[i * 2], P.ring[w * 2 + 1] = out[i * 2 + 1];
      }
      P.wr += got;
      SDL_UnlockMutex(P.lock);
      if (n <= 0 && SDL_AudioStreamAvailable(P.conv) == 0) { // end of this file: open the next one behind it
        static Tags t;
        bool more = open_track(next_pos(P.dec_pos), 0, &t);
        SDL_LockMutex(P.lock);
        if (more) {
          P.marks[P.nmarks].at = P.wr, P.marks[P.nmarks].pos = P.dec_pos, P.marks[P.nmarks].len = track_length();
          P.marks[P.nmarks++].tags = t;
        } else {
          if (P.dec) dec_close(P.dec), P.dec = NULL;
          P.dec_end = true;
        }
        SDL_UnlockMutex(P.lock);
      }
    }
    SDL_UnlockMutex(P.dec_lock);
    if (!need) SDL_Delay(8);
  }
  return 0;
}

// ---------------------------------------------------------------- sound output
static void audio_cb(void *u, Uint8 *stream, int len) {
  (void)u;
  float *o = (float *)stream;
  int frames = len / (2 * sizeof(float));
  SDL_LockMutex(P.lock);
  float g = P.volume / 100.f;
  g = g * g * g;
  int i = 0;
  for (; i < frames && P.rd < P.wr && P.state == 1; i++) {
    while (P.nmarks && P.rd >= P.marks[0].at) { // the next track begins here
      P.cur = P.marks[0].pos, P.length = P.marks[0].len, P.tags = P.marks[0].tags, P.track_start = P.marks[0].at, P.seek_base = 0;
      memmove(P.marks, P.marks + 1, --P.nmarks * sizeof P.marks[0]);
    }
    long long r = P.rd++ % RING;
    o[i * 2] = P.ring[r * 2] * g, o[i * 2 + 1] = P.ring[r * 2 + 1] * g;
  }
  for (int k = i; k < frames; k++) o[k * 2] = o[k * 2 + 1] = 0;
  if (i < frames && P.dec_end && P.rd >= P.wr && P.state == 1) P.state = 0, P.dec_end = false; // the queue has ended
  // levels for the spectrum: 16 bands, Goertzel over this buffer
  static const float F[16] = {60, 100, 160, 250, 400, 630, 1000, 1400, 2000, 2800, 4000, 5000, 6300, 8000, 10000, 12500};
  int n = frames < 1024 ? frames : 1024;
  for (int b = 0; b < 16; b++) {
    float w = 2 * cosf(2 * (float)M_PI * F[b] / P.rate), s1 = 0, s2 = 0;
    for (int k = 0; k < n; k++) {
      float s = (o[k * 2] + o[k * 2 + 1]) * .5f + w * s1 - s2;
      s2 = s1, s1 = s;
    }
    float m = sqrtf(fmaxf(0, s1 * s1 + s2 * s2 - w * s1 * s2)) / (n ? n : 1) * 8;
    float v = m > 1e-4f ? (20 * log10f(m) + 48) / 48 : 0;
    v = v < 0 ? 0 : v > 1 ? 1 : v;
    P.levels[b] = v > P.levels[b] ? v : P.levels[b] * .85f;
  }
  SDL_UnlockMutex(P.lock);
}

// ---------------------------------------------------------------- commands
static double position(void) { return P.seek_base + (P.rate ? (double)(P.rd - P.track_start) / P.rate : 0); }
static void reply_status(FILE *o) {
  int t = track_at(P.cur);
  fprintf(o, "state\t%s\nindex\t%d\nposition\t%d\ncount\t%d\npos\t%.2f\nlen\t%.2f\nshuffle\t%d\nrepeat\t%d\nvolume\t%d\nbackground\t%d\n",
          P.state == 1 ? "play" : P.state == 2 ? "pause" : "stop", t, P.cur, P.count, position(), P.length, P.shuffle, P.repeat,
          P.volume, P.background);
  fprintf(o, "path\t%s\ntitle\t%s\nartist\t%s\nalbum\t%s\ncover\t%s\nerror\t%s\n", t >= 0 ? P.queue[t] : "", P.tags.title,
          P.tags.artist, P.tags.album, P.tags.cover, P.error);
  fprintf(o, "levels");
  for (int b = 0; b < 16; b++) fprintf(o, "\t%d", (int)(P.levels[b] * 100));
  fprintf(o, "\noverlay\t%d\n", P.overlay > 0);
}
static void command(char *req, FILE *o) {
  char *body = strchr(req, '\n');
  if (body) *body++ = 0;
  char *arg = strchr(req, ' ');
  if (arg) *arg++ = 0;
  P.last_client = now();
  SDL_LockMutex(P.dec_lock);
  SDL_LockMutex(P.lock);
  if (!strcmp(req, "set")) { // set <index>, then one path per line: a new queue
    for (int i = 0; i < P.count; i++) free(P.queue[i]);
    P.count = 0;
    for (char *l = body; l && *l && P.count < MAXQ;) {
      char *e = strchr(l, '\n');
      if (e) *e = 0;
      if (*l) P.queue[P.count++] = strdup(l);
      l = e ? e + 1 : NULL;
    }
    int first = arg ? atoi(arg) : 0;
    if (first < 0 || first >= P.count) first = 0;
    shuffle_order(first);
    start(pos_of(first), 0);
    save_state();
  } else if (!strcmp(req, "jumppath") && arg) {
    for (int i = 0; i < P.count; i++)
      if (!strcmp(P.queue[i], arg)) {
        start(pos_of(i), 0);
        break;
      }
    save_state();
  } else if (!strcmp(req, "jump") && arg) {
    start(pos_of(atoi(arg)), 0);
    save_state();
  } else if (!strcmp(req, "toggle") || !strcmp(req, "play") || !strcmp(req, "pause")) {
    bool play = !strcmp(req, "play") || (!strcmp(req, "toggle") && P.state != 1);
    if (play && (P.state == 0 || !P.dec)) start(P.cur, P.seek_base > 0 && P.rd == 0 ? P.seek_base : 0);
    else if (play) P.state = 1;
    else if (P.state == 1) P.state = 2;
    save_state();
  } else if (!strcmp(req, "next") || !strcmp(req, "prev")) {
    int pos = P.cur;
    if (!strcmp(req, "next")) pos = pos + 1 >= P.count ? 0 : pos + 1;
    else if (position() < 3) pos = pos > 0 ? pos - 1 : P.count - 1;
    bool paused = P.state == 2;
    start(pos, 0);
    if (paused) P.state = 2;
    save_state();
  } else if (!strcmp(req, "seek") && arg) {
    double at = atof(arg);
    bool paused = P.state == 2;
    start(P.cur, at < 0 ? 0 : at);
    if (paused) P.state = 2;
  } else if (!strcmp(req, "shuffle") && arg) {
    int t = track_at(P.cur);
    P.shuffle = atoi(arg);
    shuffle_order(t);
    P.cur = pos_of(t), P.nmarks = 0;
    if (P.state && P.dec) { // tracks already queued behind this one may now be the wrong ones: decode from here again
      double at = position();
      bool paused = P.state == 2;
      start(P.cur, at);
      if (paused) P.state = 2;
    }
    save_state();
  } else if (!strcmp(req, "repeat") && arg) P.repeat = atoi(arg) % 3, save_state();
  else if (!strcmp(req, "volume") && arg) P.volume = atoi(arg) < 0 ? 0 : atoi(arg) > 100 ? 100 : atoi(arg), save_state();
  else if (!strcmp(req, "background") && arg) P.background = BACKGROUND_READY && atoi(arg), save_state();
  else if (!strcmp(req, "queue")) {
    for (int i = 0; i < P.count; i++) fprintf(o, "%s\n", P.queue[P.order[i]]);
  } else if (!strcmp(req, "quit")) P.quit = true;
  if (strcmp(req, "queue")) reply_status(o);
  SDL_UnlockMutex(P.lock);
  SDL_UnlockMutex(P.dec_lock);
}

static void open_overlay(void) {
  if (P.overlay > 0) {
    kill(P.overlay, SIGTERM); // the same buttons close it
    return;
  }
  pid_t p = fork();
  if (p == 0) {
    setsid();
    char s[400];
    snprintf(s, sizeof s, "%s/music.sh", dir_());
    execl("/bin/sh", "sh", s, "overlay", (char *)NULL);
    _exit(127);
  }
  if (p > 0) P.overlay = p;
}

int daemon_main(void) {
  signal(SIGPIPE, SIG_IGN);
  srand(time(NULL));
  P.lock = SDL_CreateMutex(), P.dec_lock = SDL_CreateMutex();
  load_state();
  if (SDL_Init(SDL_INIT_AUDIO) < 0) {
    fprintf(stderr, "music: %s\n", SDL_GetError());
    return 1;
  }
  SDL_AudioSpec want = {0}, have;
  want.freq = 48000, want.format = AUDIO_F32, want.channels = 2, want.samples = 1024, want.callback = audio_cb;
  P.dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
  if (!P.dev) {
    fprintf(stderr, "music: no sound output: %s\n", SDL_GetError());
    return 1;
  }
  P.rate = have.freq;
  SDL_PauseAudioDevice(P.dev, 0); // runs all the time: silence while paused
  SDL_Thread *th = SDL_CreateThread(decode_thread, "decode", NULL);
  // the command socket
  int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
  struct sockaddr_un a = {.sun_family = AF_UNIX};
  snprintf(a.sun_path, sizeof a.sun_path, "%s", music_socket());
  unlink(a.sun_path);
  if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 8)) {
    fprintf(stderr, "music: socket: %s\n", strerror(errno));
    return 1;
  }
  chmod(a.sun_path, 0600);
  P.last_client = now();
  double saved = now(), scanned = 0;
  while (!P.quit) {
    if (now() - scanned > 15) scanned = now(), pad_open(); // the in-game panel: Anbernic key (MODE) + R3
    struct pollfd pf = {s, POLLIN, 0};
    if (poll(&pf, 1, 40) > 0) {
      int c = accept4(s, NULL, NULL, SOCK_CLOEXEC);
      if (c >= 0) {
        struct timeval tv = {1, 0};
        setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        static char req[1 << 20];
        int n = 0, r;
        while (n < (int)sizeof req - 1 && (r = read(c, req + n, sizeof req - 1 - n)) > 0) n += r;
        req[n] = 0;
        while (n && req[n - 1] == '\n') req[--n] = 0;
        FILE *o = fdopen(c, "w");
        if (o) command(req, o), fclose(o);
        else close(c);
      }
    }
    int code, value;
    while (pad_next(&code, &value))
      if (value == 1 && P.background && ((code == PAD_R3 && pad_held(PAD_MODE)) || (code == PAD_MODE && pad_held(PAD_R3)))) open_overlay();
    if (P.overlay > 0 && waitpid(P.overlay, NULL, WNOHANG) == P.overlay) P.overlay = 0;
    if (P.overlay > 0) P.last_client = now();
    // without background play the music stops soon after the app is gone; with it, a finished queue ends the player later
    if (!P.background && now() - P.last_client > 5) break;
    if (P.background && P.state == 0 && now() - P.last_client > 1800) break;
    if (P.state == 1 && now() - saved > 10) {
      SDL_LockMutex(P.dec_lock);
      SDL_LockMutex(P.lock);
      save_state();
      SDL_UnlockMutex(P.lock);
      SDL_UnlockMutex(P.dec_lock);
      saved = now();
    }
  }
  P.quit = true;
  SDL_WaitThread(th, NULL);
  save_state();
  SDL_CloseAudioDevice(P.dev);
  unlink(a.sun_path);
  return 0;
}
