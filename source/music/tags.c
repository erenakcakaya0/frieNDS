// frieNDS music: song titles, artists, albums and cover pictures from ID3v2/ID3v1, FLAC and Ogg comment headers.
#include "tags.h"
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

static void put_utf8(char *o, int cap, int *n, unsigned c) {
  char b[4];
  int k = 0;
  if (c < 0x80) b[k++] = c;
  else if (c < 0x800) b[k++] = 0xC0 | c >> 6, b[k++] = 0x80 | (c & 63);
  else if (c < 0x10000) b[k++] = 0xE0 | c >> 12, b[k++] = 0x80 | (c >> 6 & 63), b[k++] = 0x80 | (c & 63);
  else b[k++] = 0xF0 | c >> 18, b[k++] = 0x80 | (c >> 12 & 63), b[k++] = 0x80 | (c >> 6 & 63), b[k++] = 0x80 | (c & 63);
  if (*n + k >= cap) return;
  memcpy(o + *n, b, k), *n += k;
}
// an ID3 text: encoding byte then text in that encoding
static void id3_text(const uint8_t *p, int len, char *o, int cap) {
  int n = 0, enc = len > 0 ? p[0] : 0;
  p++, len--;
  if (enc == 1 || enc == 2) { // UTF-16 with BOM, or big endian
    bool be = enc == 2;
    if (len >= 2 && p[0] == 0xFE && p[1] == 0xFF) be = true, p += 2, len -= 2;
    else if (len >= 2 && p[0] == 0xFF && p[1] == 0xFE) be = false, p += 2, len -= 2;
    for (int i = 0; i + 1 < len; i += 2) {
      unsigned c = be ? p[i] << 8 | p[i + 1] : p[i + 1] << 8 | p[i];
      if (!c) break;
      if (c >= 0xD800 && c < 0xDC00 && i + 3 < len) {
        unsigned c2 = be ? p[i + 2] << 8 | p[i + 3] : p[i + 3] << 8 | p[i + 2];
        c = 0x10000 + ((c - 0xD800) << 10) + (c2 - 0xDC00), i += 2;
      }
      put_utf8(o, cap, &n, c);
    }
  } else if (enc == 3) {
    for (int i = 0; i < len && p[i]; i++)
      if (n + 1 < cap) o[n++] = p[i];
  } else
    for (int i = 0; i < len && p[i]; i++) put_utf8(o, cap, &n, p[i]); // Latin-1
  o[n] = 0;
}
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t syncsafe(const uint8_t *p) { return (p[0] & 127) << 21 | (p[1] & 127) << 14 | (p[2] & 127) << 7 | (p[3] & 127); }

static bool save_picture(const uint8_t *img, size_t n, const char *stem, char *out, int cap) {
  if (!stem || n < 16) return false;
  const char *e = img[0] == 0x89 && img[1] == 'P' ? "png" : img[0] == 0xFF && img[1] == 0xD8 ? "jpg" : NULL;
  if (!e) return false;
  char p[600], tmp[620];
  snprintf(p, sizeof p, "%s.%s", stem, e);
  snprintf(tmp, sizeof tmp, "%s.part", p);
  FILE *f = fopen(tmp, "wb");
  if (!f) return false;
  bool ok = fwrite(img, 1, n, f) == n;
  fclose(f);
  if (!ok || rename(tmp, p)) return unlink(tmp), false;
  snprintf(out, cap, "%s", p);
  return true;
}

static void id3v2(FILE *f, Tags *t, const char *stem) {
  uint8_t h[10];
  if (fread(h, 1, 10, f) != 10 || memcmp(h, "ID3", 3)) return;
  int ver = h[3];
  uint32_t size = syncsafe(h + 6);
  if (size > 16 << 20) return;
  uint8_t *b = malloc(size);
  if (!b || fread(b, 1, size, f) != size) return free(b);
  uint32_t i = 0;
  if (h[5] & 0x40 && ver >= 3) i += ver == 4 ? syncsafe(b) : be32(b) + 4; // extended header
  while (i + (ver == 2 ? 6 : 10) <= size) {
    char id[5] = {0};
    uint32_t n;
    if (ver == 2) memcpy(id, b + i, 3), n = b[i + 3] << 16 | b[i + 4] << 8 | b[i + 5], i += 6;
    else memcpy(id, b + i, 4), n = ver == 4 ? syncsafe(b + i + 4) : be32(b + i + 4), i += 10;
    if (!id[0] || n > size - i) break;
    const uint8_t *p = b + i;
    if (!strcmp(id, "TIT2") || !strcmp(id, "TT2")) id3_text(p, n, t->title, sizeof t->title);
    else if (!strcmp(id, "TPE1") || !strcmp(id, "TP1")) id3_text(p, n, t->artist, sizeof t->artist);
    else if (!strcmp(id, "TALB") || !strcmp(id, "TAL")) id3_text(p, n, t->album, sizeof t->album);
    else if ((!strcmp(id, "APIC") || !strcmp(id, "PIC")) && !*t->cover && n > 8) {
      int enc = p[0];
      uint32_t k = 1;
      if (ver == 2) k += 3; // image format, 3 letters
      else
        while (k < n && p[k]) k++; // MIME type
      if (ver != 2) k++;
      k++; // picture type
      if (enc == 1 || enc == 2) { // description, UTF-16: ends with two zero bytes
        while (k + 1 < n && (p[k] || p[k + 1])) k += 2;
        k += 2;
      } else {
        while (k < n && p[k]) k++;
        k++;
      }
      if (k < n) save_picture(p + k, n - k, stem, t->cover, sizeof t->cover);
    }
    i += n;
  }
  free(b);
}

static void id3v1(FILE *f, Tags *t) {
  uint8_t b[128];
  if (fseek(f, -128, SEEK_END) || fread(b, 1, 128, f) != 128 || memcmp(b, "TAG", 3)) return;
  char *dst[3] = {t->title, t->artist, t->album};
  for (int k = 0; k < 3; k++) {
    if (*dst[k]) continue;
    int n = 0;
    for (int i = 0; i < 30 && b[3 + k * 30 + i]; i++) put_utf8(dst[k], 160, &n, b[3 + k * 30 + i]);
    while (n && dst[k][n - 1] == ' ') n--;
    dst[k][n] = 0;
  }
}

// "KEY=value" comments (FLAC and Ogg share the format)
static void comments(const uint8_t *p, size_t len, Tags *t) {
  if (len < 8) return;
  uint32_t vl = le32(p);
  if (vl > len - 8) return;
  size_t i = 4 + vl;
  uint32_t n = le32(p + i);
  i += 4;
  for (uint32_t k = 0; k < n && i + 4 <= len; k++) {
    uint32_t l = le32(p + i);
    i += 4;
    if (l > len - i) break;
    const char *c = (const char *)p + i;
    struct {
      const char *key;
      char *dst;
    } m[3] = {{"TITLE=", t->title}, {"ARTIST=", t->artist}, {"ALBUM=", t->album}};
    for (int j = 0; j < 3; j++) {
      size_t kl = strlen(m[j].key);
      if (l > kl && !strncasecmp(c, m[j].key, kl) && !*m[j].dst) {
        size_t v = l - kl < 159 ? l - kl : 159;
        memcpy(m[j].dst, c + kl, v), m[j].dst[v] = 0;
      }
    }
    i += l;
  }
}

static void flac(FILE *f, Tags *t, const char *stem) {
  uint8_t h[4];
  if (fread(h, 1, 4, f) != 4 || memcmp(h, "fLaC", 4)) return;
  for (int last = 0; !last;) {
    if (fread(h, 1, 4, f) != 4) return;
    last = h[0] & 0x80;
    int type = h[0] & 127;
    uint32_t n = h[1] << 16 | h[2] << 8 | h[3];
    if ((type == 4 || (type == 6 && stem && !*t->cover)) && n < 16 << 20) {
      uint8_t *b = malloc(n);
      if (!b || fread(b, 1, n, f) != n) return free(b);
      if (type == 4) comments(b, n, t);
      else if (n > 32) { // picture: type, MIME, description, size, then the data
        uint32_t i = 4, ml = be32(b + i);
        i += 4 + ml;
        if (i + 4 <= n) {
          uint32_t dl = be32(b + i);
          i += 4 + dl + 16;
          if (i + 4 <= n) {
            uint32_t sz = be32(b + i);
            if (i + 4 + sz <= n) save_picture(b + i + 4, sz, stem, t->cover, sizeof t->cover);
          }
        }
      }
      free(b);
    } else if (fseek(f, n, SEEK_CUR))
      return;
  }
}

static void ogg(FILE *f, Tags *t) { // the comment packet is near the start; good enough when it fits in one page
  uint8_t b[65536];
  size_t n = fread(b, 1, sizeof b, f);
  for (size_t i = 0; i + 16 < n; i++) {
    if (!memcmp(b + i, "\x03vorbis", 7)) return comments(b + i + 7, n - i - 7, t);
    if (!memcmp(b + i, "OpusTags", 8)) return comments(b + i + 8, n - i - 8, t);
  }
}

static void folder_cover(const char *path, Tags *t) {
  char dir[600];
  snprintf(dir, sizeof dir, "%s", path);
  char *s = strrchr(dir, '/');
  if (!s) return;
  *s = 0;
  static const char *names[] = {"cover.jpg", "cover.png", "folder.jpg", "folder.png", "front.jpg", "front.png", "Cover.jpg", "Folder.jpg", "AlbumArt.jpg", NULL};
  for (int i = 0; names[i]; i++) {
    char p[700];
    snprintf(p, sizeof p, "%s/%s", dir, names[i]);
    if (!access(p, R_OK)) {
      snprintf(t->cover, sizeof t->cover, "%s", p);
      return;
    }
  }
}

void tags_read(const char *path, Tags *t, const char *stem) {
  memset(t, 0, sizeof *t);
  FILE *f = fopen(path, "rb");
  if (f) {
    const char *e = strrchr(path, '.');
    e = e ? e + 1 : "";
    if (!strcasecmp(e, "flac")) flac(f, t, stem);
    else if (!strcasecmp(e, "ogg") || !strcasecmp(e, "oga") || !strcasecmp(e, "opus")) ogg(f, t);
    else {
      id3v2(f, t, stem);
      if (!strcasecmp(e, "mp3")) id3v1(f, t);
    }
    fclose(f);
  }
  if (!*t->cover) folder_cover(path, t);
  if (!*t->title) { // file name without the extension and a leading track number
    const char *b = strrchr(path, '/');
    b = b ? b + 1 : path;
    snprintf(t->title, sizeof t->title, "%s", b);
    char *d = strrchr(t->title, '.');
    if (d) *d = 0;
    char *q = t->title;
    while (isdigit((unsigned char)*q)) q++;
    if (q > t->title && q - t->title <= 3 && (*q == ' ' || *q == '-' || *q == '.' || *q == '_')) {
      while (*q == ' ' || *q == '-' || *q == '.' || *q == '_') q++;
      if (*q) memmove(t->title, q, strlen(q) + 1);
    }
  }
  if (!*t->album) { // the folder's name
    char dir[600];
    snprintf(dir, sizeof dir, "%s", path);
    char *s = strrchr(dir, '/');
    if (s) {
      *s = 0;
      s = strrchr(dir, '/');
      snprintf(t->album, sizeof t->album, "%s", s ? s + 1 : dir);
    }
  }
}
