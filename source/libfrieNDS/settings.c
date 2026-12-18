#include "common.h"
#include <sys/wait.h>

void *real_symbol(const char *name_) {
  void *p = dlsym(RTLD_NEXT, name_);
  if (!p) p = dlsym(RTLD_DEFAULT, name_);
  return p;
}
void log_line(const char *b, ...) {
  FILE *f = fopen("/storage/.config/frieNDS/frieNDS.log", "a");
  if (!f) return;
  char z[32];
  time_t t = time(NULL);
  strftime(z, sizeof z, "%F %T", localtime(&t));
  fprintf(f, "%s ", z);
  va_list a;
  va_start(a, b);
  vfprintf(f, b, a);
  va_end(a);
  fputc('\n', f);
  fclose(f);
}
double now_sec(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec + t.tv_nsec * 1e-9;
}

// ---- frieNDS.ini: ad=deger
static char ini_text[4096];
static bool find_value(const char *buffer_, const char *name_, char *c, int n) {
  size_t u = strlen(name_);
  const char *p = buffer_;
  while (p && *p) {
    if (!strncmp(p, name_, u) && p[u] == '=') {
      p += u + 1;
      int i = 0;
      while (*p && *p != '\n' && *p != '\r' && i < n - 1) c[i++] = *p++;
      c[i] = 0;
      return true;
    }
    p = strchr(p, '\n');
    if (p) p++;
  }
  return false;
}
static char *read_file(const char *path, long *size) {
  int fd = open(path, O_RDONLY);
  if (fd < 0) return NULL;
  struct stat s;
  if (fstat(fd, &s) || !S_ISREG(s.st_mode)) {
    close(fd);
    return NULL;
  }
  char *b = malloc(s.st_size + 1);
  long n = 0, r;
  while (n < s.st_size && (r = read(fd, b + n, s.st_size - n)) > 0) n += r;
  b[n] = 0;
  close(fd);
  if (size) *size = n;
  return b;
}
static void write_file(const char *path, const char *b, size_t n) { // yarim kalmis dosya birakmaz
  char g[300];
  snprintf(g, sizeof g, "%s.yeni", path);
  FILE *f = fopen(g, "w");
  if (!f) return;
  bool on_dpad = fwrite(b, 1, n, f) == n;
  on_dpad = !fclose(f) && on_dpad;
  if (on_dpad) rename(g, path);
  else unlink(g);
}
void settings_load(void) {
  char *b = read_file(BASE_DIR "/frieNDS.ini", NULL);
  snprintf(ini_text, sizeof ini_text, "%s", b ? b : "");
  free(b);
}
const char *get_str(const char *name_, const char *fallback) {
  static char c[8][256];
  static int k;
  k = (k + 1) & 7;
  return find_value(ini_text, name_, c[k], 256) ? c[k] : fallback;
}
int get_int(const char *name_, int v) {
  char c[32];
  return find_value(ini_text, name_, c, 32) && *c ? atoi(c) : v;
}
void set_str(const char *name_, const char *d) {
  char y[4096];
  int n = 0;
  size_t u = strlen(name_);
  const char *p = ini_text;
  bool present = false;
  while (*p) {
    const char *s = strchr(p, '\n');
    int l = s ? s - p : (int)strlen(p);
    if (!strncmp(p, name_, u) && p[u] == '=') {
      if (!present) n += snprintf(y + n, sizeof y - n, "%s=%s\n", name_, d);
      present = true;
    } else if (l) n += snprintf(y + n, sizeof y - n, "%.*s\n", l, p);
    p += l + (s != NULL);
    if (n > 3800) break;
  }
  if (!present) n += snprintf(y + n, sizeof y - n, "%s=%s\n", name_, d);
  memcpy(ini_text, y, n + 1);
  write_file(BASE_DIR "/frieNDS.ini", ini_text, n);
}
void set_int(const char *name_, int d) {
  char c[16];
  snprintf(c, 16, "%d", d);
  set_str(name_, c);
}

#define SYSTEM_CFG "/storage/.config/system/configs/system.cfg"
void system_get(const char *name_, char *c, int n) {
  *c = 0;
  char *b = read_file(SYSTEM_CFG, NULL);
  if (b) find_value(b, name_, c, n);
  free(b);
}
void system_set(const char *name_,
                const char *d) { // ROCKNIX'in kendi set_setting islevi; deger kabuga metin olarak degil arguman olarak gider
  const char *a[] = {"/bin/sh", "-c", ". /etc/profile >/dev/null 2>&1; set_setting \"$1\" \"$2\"", "frieNDS", name_, d, NULL};
  pid_t p = fork();
  if (!p) {
    execv(a[0], (char **)a);
    _exit(1);
  }
  if (p > 0) waitpid(p, NULL, 0);
}
void es_setting(const char *name_, const char *v, char *c, int n) {
  snprintf(c, n, "%s", v);
  char *b = read_file(ES_DIR "/es_settings.cfg", NULL), k[80];
  if (!b) return;
  snprintf(k, sizeof k, "name=\"%s\" value=\"", name_);
  char *p = strstr(b, k);
  if (p) {
    p += strlen(k);
    int i = 0;
    while (*p && *p != '"' && i < n - 1) c[i++] = *p++;
    c[i] = 0;
  }
  free(b);
}
static void spawn_with(const char *const *a, int input) {
  pid_t p = fork();
  if (!p) {
    if (!fork()) {
      setsid();
      int s = open("/dev/null", O_RDWR);
      dup2(input >= 0 ? input : s, 0);
      dup2(s, 1);
      dup2(s, 2);
      execv(a[0], (char **)a);
    }
    _exit(0);
  }
  if (p > 0) waitpid(p, NULL, 0);
}
void spawn(const char *const *a) { spawn_with(a, -1); }
void run_sync_input(const char *job, const char *input) {
  const char *a[] = {"/usr/bin/env", "python3", "-I", BASE_DIR "/sync.py", job, NULL};
  int p[2];
  if (pipe2(p, O_CLOEXEC)) return;
  write(p[1], input, strlen(input)); // boru tamponu 64 KB, beklemez
  close(p[1]);
  spawn_with(a, p[0]);
  close(p[0]);
}
bool server_ready(void) {
  char *b = read_file(BASE_DIR "/server.conf", NULL), v[300];
  bool ok = b != NULL;
  for (int i = 0; ok && i < 3; i++) {
    static const char *K[] = {"api_key", "project", "verifier"};
    ok = find_value(b, K[i], v, sizeof v) && *v;
  }
  free(b);
  return ok;
}
void run_sync(const char *is, const char *arg) {
  const char *a[] = {"/usr/bin/env", "nice", "-n", "15", "python3", "-I", BASE_DIR "/sync.py", is, arg, NULL};
  spawn(a);
}

// ---- metinler: <tema>/lang/<kod>.txt
char lang_[8] = "en";
static char *buffer_, *buffer_en;
void lang_load(void) {
  char d[32];
  system_get("system.language", d, sizeof d);
  snprintf(lang_, sizeof lang_, "%.2s", *d ? d : "en");
  const char *t = getenv("FRIENDS_THEME");
  char y[400];
  if (!t) t = "/storage/roms/themes/frieNDS";
  free(buffer_);
  free(buffer_en);
  snprintf(y, sizeof y, "%s/lang/%s.txt", t, lang_);
  buffer_ = read_file(y, NULL);
  snprintf(y, sizeof y, "%s/lang/en.txt", t);
  buffer_en = read_file(y, NULL);
}
const char *T(const char *k) { // onbellek icerige gore: anahtar tablodan (hata kodu) da gelebilir
  static struct {
    char *k, *c, *m;
  } o[400];
  static int n;
  int i = 0;
  while (i < n && strcmp(o[i].k, k)) i++;
  if (i < n && o[i].m == buffer_) return o[i].c;
  char c[1600];
  if (!(buffer_ && find_value(buffer_, k, c, sizeof c)) && !(buffer_en && find_value(buffer_en, k, c, sizeof c))) return k;
  if (i == 400) return k;
  if (i == n) o[n++].k = strdup(k);
  o[i].c = strdup(c); // eskisi ekranda olabilir, birakilir; yalniz dil degisince olur
  o[i].m = buffer_;
  return o[i].c;
}
const char *player_name(void) {
  const char *a = get_str("ad", "");
  return *a ? a : T("player");
}
void format_time(const char *seconds, char *c, int n) {
  long s = atol(seconds), sa = s / 3600, drag_ = s / 60 % 60;
  if (sa) snprintf(c, n, "%ld %s %ld %s", sa, T("hour"), drag_, T("min"));
  else if (drag_) snprintf(c, n, "%ld %s", drag_, T("min"));
  else snprintf(c, n, "%ld %s", s, T("sec"));
}

// ---- tablolar: sekmeyle ayrilmis
bool table_refresh(Table *t, const char *path) {
  struct stat s;
  bool missing = stat(path, &s);
  if (missing ? (t->n == 0 && !strcmp(t->path, path))
              : (t->mt == s.st_mtime && t->size == s.st_size && t->ino == (long)s.st_ino && !strcmp(t->path, path)))
    return false;
  for (int i = 0; i < t->n; i++) free(t->rows_[i]);
  free(t->rows_);
  free(t->buf);
  memset(t, 0, sizeof *t);
  snprintf(t->path, sizeof t->path, "%s", path);
  if (missing) return true;
  t->mt = s.st_mtime;
  t->size = s.st_size;
  t->ino = s.st_ino;
  t->buf = read_file(path, NULL);
  if (!t->buf) return true;
  int k = 0;
  char *sk, *l = strtok_r(t->buf, "\n", &sk);
  while (l) {
    if (t->n == k) t->rows_ = realloc(t->rows_, (k = k ? k * 2 : 64) * sizeof *t->rows_);
    char **h = calloc(13, sizeof *h);
    int c = 0;
    while (l && c < 12) h[c++] = strsep(&l, "\t");
    t->rows_[t->n++] = h;
    l = strtok_r(NULL, "\n", &sk);
  }
  return true;
}
const char *cell(Table *t, int i, int s) { return i >= 0 && i < t->n && s < 12 && t->rows_[i][s] ? t->rows_[i][s] : ""; }

// ---- gamelist.xml'den tek oyun: ad ve gorseller
static void xml_unescape(char *s) {
  static const char *k[][2] = {{"&amp;", "&"}, {"&apos;", "'"}, {"&quot;", "\""}, {"&lt;", "<"}, {"&gt;", ">"}, {"&#39;", "'"}};
  char *o = s;
  while (*s) {
    int i = 0;
    if (*s == '&')
      for (i = 0; i < 6; i++)
        if (!strncmp(s, k[i][0], strlen(k[i][0]))) {
          *o++ = *k[i][1];
          s += strlen(k[i][0]);
          break;
        }
    if (*s && (i == 0 || i == 6)) {
      if (i == 0 && *s == '&') continue;
      *o++ = *s++;
    }
  }
  *o = 0;
}
static bool xml_tag(const char *a, const char *b, const char *e, char *c, int n) {
  char x[24];
  snprintf(x, sizeof x, "<%s>", e);
  const char *p = memmem(a, b - a, x, strlen(x));
  if (!p) return false;
  p += strlen(x);
  int i = 0;
  while (p < b && *p != '<' && i < n - 1) c[i++] = *p++;
  c[i] = 0;
  xml_unescape(c);
  return i > 0;
}
static void absolute_path(const char *k, char *y, int n) {
  if (!strncmp(y, "./", 2)) {
    char b[600];
    snprintf(b, sizeof b, "%s/%s", k, y + 2);
    snprintf(y, n, "%s", b);
  }
  if (*y && access(y, R_OK)) *y = 0;
}
bool find_game(const char *rom, char *name_, char *shot, char *thumb, int n) {
  char k[512], y[600], a[600];
  snprintf(k, sizeof k, "%s", rom);
  char *s = strrchr(k, '/');
  if (!s) return false;
  *s = 0;
  const char *dosya = s + 1;
  snprintf(name_, n, "%s", dosya);
  char *u = strrchr(name_, '.');
  if (u) *u = 0;
  *shot = *thumb = 0;
  char kok[300];
  snprintf(kok, sizeof kok, "%s", name_);
  char bottom_y[300];
  *bottom_y = 0;
  char *g = NULL; // alt klasordeki oyunlar icin ust klasorlere de bak
  for (int d = 0; d < 4 && !g; d++) {
    snprintf(y, sizeof y, "%s/gamelist.xml", k);
    g = read_file(y, NULL);
    if (!g) {
      char *b = strrchr(k, '/');
      if (!b || b == k) break;
      char t[300];
      snprintf(t, sizeof t, "%s/%s", b + 1, bottom_y);
      snprintf(bottom_y, sizeof bottom_y, "%s", t);
      *b = 0;
    }
  }
  bool found = false;
  if (g) {
    for (const char *p = g; !found && (p = strstr(p, "<game")); p++) {
      if (p[5] != '>' && p[5] != ' ') continue;
      const char *b = strstr(p, "</game>");
      if (!b) break;
      if (xml_tag(p, b, "path", y, sizeof y)) {
        snprintf(a, sizeof a, "./%s%s", bottom_y, dosya);
        if (!strcmp(y, a) || !strcmp(y, rom)) {
          found = true;
          char t[600];
          if (xml_tag(p, b, "name", t, n)) snprintf(name_, n, "%s", t);
          if (xml_tag(p, b, "image", t, n)) snprintf(shot, n, "%s", t);
          if (xml_tag(p, b, "thumbnail", t, n)) snprintf(thumb, n, "%s", t);
        }
      }
      p = b;
    }
    free(g);
  }
  absolute_path(k, shot, n);
  absolute_path(k, thumb, n);
  if (!*thumb) {
    snprintf(thumb, n, "%s/images/%s-thumb.png", k, kok);
    if (access(thumb, R_OK)) *thumb = 0;
  }
  if (!*shot) {
    snprintf(shot, n, "%s/images/%s-image.png", k, kok);
    if (access(shot, R_OK)) *shot = 0;
  }
  return found;
}
// ---- oynama suresi: yol, sistem, ad, saniye, kez, son
void add_playtime(const char *rom, const char *sysname, const char *name_, long seconds) {
  Table t = {0};
  table_refresh(&t, DATA_DIR "/playtime.tsv");
  FILE *f = fopen(DATA_DIR "/playtime.tsv.yeni", "w");
  if (!f) return;
  bool present = false;
  for (int i = 0; i < t.n; i++) {
    if (!strcmp(cell(&t, i, 0), rom)) {
      present = true;
      fprintf(f, "%s\t%s\t%s\t%ld\t%d\t%ld\n", rom, sysname, name_, atol(cell(&t, i, 3)) + seconds, atoi(cell(&t, i, 4)) + 1,
              (long)time(NULL));
    } else
      fprintf(f, "%s\t%s\t%s\t%s\t%s\t%s\n", cell(&t, i, 0), cell(&t, i, 1), cell(&t, i, 2), cell(&t, i, 3), cell(&t, i, 4),
              cell(&t, i, 5));
  }
  if (!present) fprintf(f, "%s\t%s\t%s\t%ld\t1\t%ld\n", rom, sysname, name_, seconds, (long)time(NULL));
  if (!fclose(f)) rename(DATA_DIR "/playtime.tsv.yeni", DATA_DIR "/playtime.tsv");
  table_refresh(&t, "/yok");
}
