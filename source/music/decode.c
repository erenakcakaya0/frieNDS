// frieNDS music: audio file decoders. MP3, FLAC, WAV and Ogg Vorbis are built in (dr_libs, stb_vorbis: public domain);
// Opus uses the system's libopusfile when it is there; anything else (M4A/AAC...) goes through ffmpeg if it is installed.
#include "decode.h"
#include <dlfcn.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/wait.h>
#include <unistd.h>
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO_DEPRECATION
#include "dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#include "dr_flac.h"
#define DR_WAV_IMPLEMENTATION
#include "dr_wav.h"
#undef STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

enum { K_MP3, K_FLAC, K_WAV, K_VORBIS, K_OPUS, K_PIPE };
struct Decoder {
  int kind, rate, ch;
  double length;
  char path[1024];
  union {
    drmp3 mp3;
    drflac *flac;
    drwav wav;
    stb_vorbis *vorbis;
    void *opus;
    struct {
      int fd;
      pid_t pid;
    } pipe;
  } u;
};

// ---- libopusfile, loaded only when an Opus file is played
static struct {
  bool tried, ok;
  void *(*open_file)(const char *, int *);
  int (*read_float_stereo)(void *, float *, int);
  long long (*pcm_total)(void *, int);
  int (*pcm_seek)(void *, long long);
  void (*free_)(void *);
} OP;
static bool opus_lib(void) {
  if (OP.tried) return OP.ok;
  OP.tried = true;
  void *h = dlopen("libopusfile.so.0", RTLD_NOW | RTLD_LOCAL);
  if (!h) return false;
  OP.open_file = (void *(*)(const char *, int *))dlsym(h, "op_open_file");
  OP.read_float_stereo = (int (*)(void *, float *, int))dlsym(h, "op_read_float_stereo");
  OP.pcm_total = (long long (*)(void *, int))dlsym(h, "op_pcm_total");
  OP.pcm_seek = (int (*)(void *, long long))dlsym(h, "op_pcm_seek");
  OP.free_ = (void (*)(void *))dlsym(h, "op_free");
  return OP.ok = OP.open_file && OP.read_float_stereo && OP.pcm_total && OP.pcm_seek && OP.free_;
}

// ---- ffmpeg as a last resort: decodes to 48 kHz stereo float on a pipe
static bool have_ffmpeg(void) {
  static int have = -1;
  if (have < 0) {
    const char *dirs[] = {"/usr/bin/ffmpeg", "/usr/local/bin/ffmpeg", "/storage/bin/ffmpeg"};
    have = 0;
    for (int i = 0; i < 3; i++)
      if (!access(dirs[i], X_OK)) have = 1;
  }
  return have;
}
static bool pipe_start(Decoder *d, double at) {
  int p[2];
  if (pipe(p)) return false;
  pid_t pid = fork();
  if (pid < 0) return close(p[0]), close(p[1]), false;
  if (!pid) {
    char ss[32];
    snprintf(ss, sizeof ss, "%.3f", at);
    dup2(p[1], 1);
    close(p[0]), close(p[1]);
    int n = open("/dev/null", 0);
    if (n >= 0) dup2(n, 0), dup2(n, 2);
    execlp("ffmpeg", "ffmpeg", "-v", "quiet", "-ss", ss, "-i", d->path, "-vn", "-f", "f32le", "-ac", "2", "-ar", "48000", "-",
           (char *)NULL);
    _exit(127);
  }
  close(p[1]);
  d->u.pipe.fd = p[0], d->u.pipe.pid = pid;
  return true;
}
static void pipe_stop(Decoder *d) { // closing first: ffmpeg may be stuck writing to a full pipe
  if (d->u.pipe.fd >= 0) close(d->u.pipe.fd);
  if (d->u.pipe.pid > 0) kill(d->u.pipe.pid, SIGKILL), waitpid(d->u.pipe.pid, NULL, 0);
  d->u.pipe.pid = -1, d->u.pipe.fd = -1;
}

static const char *ext(const char *p) {
  const char *e = strrchr(p, '.');
  return e ? e + 1 : "";
}
bool dec_supported(const char *path) {
  const char *e = ext(path);
  static const char *builtin[] = {"mp3", "flac", "wav", "ogg", "oga", NULL}, *other[] = {"opus", "m4a", "aac", "wma", "alac", "ape", "mka", "webm", NULL};
  for (int i = 0; builtin[i]; i++)
    if (!strcasecmp(e, builtin[i])) return true;
  for (int i = 0; other[i]; i++)
    if (!strcasecmp(e, other[i])) return (!strcasecmp(e, "opus") && opus_lib()) || have_ffmpeg();
  return false;
}

Decoder *dec_open(const char *path) {
  Decoder *d = calloc(1, sizeof *d);
  snprintf(d->path, sizeof d->path, "%s", path);
  const char *e = ext(path);
  if (!strcasecmp(e, "mp3") && drmp3_init_file(&d->u.mp3, path, NULL)) {
    d->kind = K_MP3, d->rate = d->u.mp3.sampleRate, d->ch = d->u.mp3.channels;
    drmp3_uint64 n = drmp3_get_pcm_frame_count(&d->u.mp3);
    d->length = d->rate ? (double)n / d->rate : 0;
    drmp3_seek_to_pcm_frame(&d->u.mp3, 0);
    return d;
  }
  if (!strcasecmp(e, "flac") && (d->u.flac = drflac_open_file(path, NULL))) {
    d->kind = K_FLAC, d->rate = d->u.flac->sampleRate, d->ch = d->u.flac->channels;
    d->length = d->rate ? (double)d->u.flac->totalPCMFrameCount / d->rate : 0;
    return d;
  }
  if (!strcasecmp(e, "wav") && drwav_init_file(&d->u.wav, path, NULL)) {
    d->kind = K_WAV, d->rate = d->u.wav.sampleRate, d->ch = d->u.wav.channels;
    d->length = d->rate ? (double)d->u.wav.totalPCMFrameCount / d->rate : 0;
    return d;
  }
  if ((!strcasecmp(e, "ogg") || !strcasecmp(e, "oga")) && (d->u.vorbis = stb_vorbis_open_filename(path, NULL, NULL))) {
    stb_vorbis_info i = stb_vorbis_get_info(d->u.vorbis);
    d->kind = K_VORBIS, d->rate = i.sample_rate, d->ch = i.channels;
    d->length = stb_vorbis_stream_length_in_seconds(d->u.vorbis);
    return d;
  }
  if (!strcasecmp(e, "opus") && opus_lib()) {
    int err = 0;
    if ((d->u.opus = OP.open_file(path, &err))) {
      d->kind = K_OPUS, d->rate = 48000, d->ch = 2;
      long long n = OP.pcm_total(d->u.opus, -1);
      d->length = n > 0 ? n / 48000.0 : 0;
      return d;
    }
  }
  if (have_ffmpeg() && strcasecmp(e, "mp3") && strcasecmp(e, "flac") && strcasecmp(e, "wav")) {
    d->kind = K_PIPE, d->rate = 48000, d->ch = 2, d->u.pipe.fd = -1, d->u.pipe.pid = -1;
    if (pipe_start(d, 0)) return d;
  }
  free(d);
  return NULL;
}

int dec_rate(const Decoder *d) { return d->rate; }
int dec_channels(const Decoder *d) { return d->ch; }
double dec_length(const Decoder *d) { return d->length; }

int dec_read(Decoder *d, float *out, int frames) {
  switch (d->kind) {
  case K_MP3: return (int)drmp3_read_pcm_frames_f32(&d->u.mp3, frames, out);
  case K_FLAC: return (int)drflac_read_pcm_frames_f32(d->u.flac, frames, out);
  case K_WAV: return (int)drwav_read_pcm_frames_f32(&d->u.wav, frames, out);
  case K_VORBIS: return stb_vorbis_get_samples_float_interleaved(d->u.vorbis, d->ch, out, frames * d->ch);
  case K_OPUS: {
    int n = OP.read_float_stereo(d->u.opus, out, frames * 2);
    return n < 0 ? 0 : n;
  }
  case K_PIPE: {
    int want = frames * 2 * (int)sizeof(float), got = 0;
    while (got < want) {
      ssize_t r = read(d->u.pipe.fd, (char *)out + got, want - got);
      if (r <= 0) break;
      got += r;
    }
    return got / (2 * (int)sizeof(float));
  }
  }
  return 0;
}

bool dec_seek(Decoder *d, double sec) {
  if (sec < 0) sec = 0;
  unsigned long long f = (unsigned long long)(sec * d->rate);
  switch (d->kind) {
  case K_MP3: return drmp3_seek_to_pcm_frame(&d->u.mp3, f);
  case K_FLAC: return drflac_seek_to_pcm_frame(d->u.flac, f);
  case K_WAV: return drwav_seek_to_pcm_frame(&d->u.wav, f);
  case K_VORBIS: return stb_vorbis_seek(d->u.vorbis, (unsigned)f);
  case K_OPUS: return OP.pcm_seek(d->u.opus, (long long)f) == 0;
  case K_PIPE: pipe_stop(d); return pipe_start(d, sec);
  }
  return false;
}

void dec_close(Decoder *d) {
  if (!d) return;
  switch (d->kind) {
  case K_MP3: drmp3_uninit(&d->u.mp3); break;
  case K_FLAC: drflac_close(d->u.flac); break;
  case K_WAV: drwav_uninit(&d->u.wav); break;
  case K_VORBIS: stb_vorbis_close(d->u.vorbis); break;
  case K_OPUS: OP.free_(d->u.opus); break;
  case K_PIPE: pipe_stop(d); break;
  }
  free(d);
}
