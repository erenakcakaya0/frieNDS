// RetroArch network command client: READ_CORE_MEMORY, and WRITE_CORE_MEMORY for the optional item use (actions.c).
#include <arpa/inet.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "emerald.h"

#define CHUNK 1024 // bytes per request: keeps replies small for older RetroArch versions
static int sock_ = -1;
static struct sockaddr_in to_;
static bool no_map_;

bool ra_open(const char *host, int port) {
  sock_ = socket(AF_INET, SOCK_DGRAM, 0);
  if (sock_ < 0) return false;
  memset(&to_, 0, sizeof to_);
  to_.sin_family = AF_INET;
  to_.sin_port = htons(port);
  inet_pton(AF_INET, host, &to_.sin_addr);
  return true;
}
void ra_close(void) {
  if (sock_ >= 0) close(sock_);
  sock_ = -1;
}

static int hexval(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static int read_chunk(uint32_t addr, uint8_t *out, int n) {
  char q[64], r[CHUNK * 3 + 128];
  int ql = snprintf(q, sizeof q, "READ_CORE_MEMORY %x %d\n", addr, n);
  // drain stale replies
  while (recv(sock_, r, sizeof r, MSG_DONTWAIT) > 0) {}
  for (int attempt = 0; attempt < 2; attempt++) {
    if (sendto(sock_, q, ql, 0, (struct sockaddr *)&to_, sizeof to_) < 0) return -1;
    struct pollfd p = {sock_, POLLIN, 0};
    while (poll(&p, 1, 150) > 0) {
      int l = recv(sock_, r, sizeof r - 1, 0);
      if (l <= 0) break;
      r[l] = 0;
      unsigned a;
      int used = 0;
      if (sscanf(r, "READ_CORE_MEMORY %x%n", &a, &used) != 1 || a != addr) continue; // not ours
      char *s = r + used;
      while (*s == ' ') s++;
      if (*s == '-') { // "-1 no memory map defined" or "-1 address not mapped"
        if (strstr(s, "map defined") || strstr(s, "no memory map")) no_map_ = true;
        return no_map_ ? -2 : -3;
      }
      int k = 0;
      while (k < n) {
        while (*s == ' ') s++;
        int h = hexval(s[0]), l2 = hexval(s[1]);
        if (h < 0 || l2 < 0) break;
        out[k++] = (uint8_t)(h * 16 + l2);
        s += 2;
      }
      return k == n ? n : -3;
    }
  }
  return -1;
}

int ra_read(uint32_t addr, void *buf, int n) {
  uint8_t *o = buf;
  for (int i = 0; i < n; i += CHUNK) {
    int m = n - i < CHUNK ? n - i : CHUNK;
    int r = read_chunk(addr + i, o + i, m);
    if (r < 0) return r == -3 ? -1 : r;
  }
  return n;
}

int ra_write(uint32_t addr, const void *buf, int n) {
  if (n <= 0 || n > 64 || sock_ < 0) return -1;
  const uint8_t *b = buf;
  char q[64 + 64 * 3], r[256];
  int ql = snprintf(q, sizeof q, "WRITE_CORE_MEMORY %x", addr);
  for (int i = 0; i < n; i++) ql += snprintf(q + ql, sizeof q - ql, " %02X", b[i]);
  q[ql++] = '\n';
  while (recv(sock_, r, sizeof r, MSG_DONTWAIT) > 0) {}
  if (sendto(sock_, q, ql, 0, (struct sockaddr *)&to_, sizeof to_) < 0) return -1;
  struct pollfd p = {sock_, POLLIN, 0};
  while (poll(&p, 1, 300) > 0) {
    int l = recv(sock_, r, sizeof r - 1, 0);
    if (l <= 0) break;
    r[l] = 0;
    unsigned a;
    int k, used = 0;
    if (sscanf(r, "WRITE_CORE_MEMORY %x%n", &a, &used) != 1 || a != addr) continue;
    return sscanf(r + used, "%d", &k) == 1 && k == n ? n : -3;
  }
  return -1; // no answer: do not assume it was written
}

// ROM never changes while the game runs: 4 KiB pages are fetched once.
#define PAGE 4096
static uint8_t *pages_[32 * 1024 * 1024 / PAGE];
const uint8_t *rom(uint32_t addr, int n) {
  if (addr < 0x08000000 || addr + n > 0x0A000000 || n > PAGE) return NULL;
  uint32_t off = addr - 0x08000000, p = off / PAGE;
  if ((off + n - 1) / PAGE != p) { // crosses a page: copy both into a scratch buffer
    static uint8_t tmp[PAGE];
    const uint8_t *a = rom(addr, PAGE - off % PAGE), *b;
    if (!a) return NULL;
    int first = PAGE - off % PAGE;
    memcpy(tmp, a, first);
    if (!(b = rom(addr + first, n - first))) return NULL;
    memcpy(tmp + first, b, n - first);
    return tmp;
  }
  if (!pages_[p]) {
    uint8_t *m = malloc(PAGE);
    if (ra_read(0x08000000 + p * PAGE, m, PAGE) != PAGE) {
      free(m);
      return NULL;
    }
    pages_[p] = m;
  }
  return pages_[p] + off % PAGE;
}
