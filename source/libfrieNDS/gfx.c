#include "common.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_HDR
#include "stb_image.h"
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include "gl.h"
#define X(r, n, a) r(*p_##n) a;
GLF(X)
#undef X

Theme theme;
bool single_panel;
float scale = 1;
static int PG, PY; // pencere
static struct {
  int x, y, g, yk;
} P[2];
static void *gl_context; // dokularin ait oldugu GL baglami
static GLuint prog, vbo, vao, capture_tex;
static int capture_w, capture_h;
static GLint u_s;
static float KX, KY;

typedef struct {
  float x, y, u, v;
  unsigned char c[4];
  float e[4];
} Vertex;
#define MAX_VERTS 6000
static Vertex verts[MAX_VERTS];
static int vert_count;
static GLuint cur_tex;

static const char *VS =
    "attribute vec2 a_p;attribute vec2 a_uv;attribute vec4 a_c;attribute vec4 a_e;varying vec2 v_uv;varying vec4 v_c;varying "
    "vec4 v_e;void main(){v_uv=a_uv;v_c=a_c;v_e=a_e;gl_Position=vec4(a_p.x/320.-1.,1.-a_p.y/240.,0.,1.);}";
static const char *FS =
    "precision highp float;varying vec2 v_uv;varying vec4 v_c;varying vec4 v_e;uniform sampler2D u_t;uniform float u_s;void "
    "main(){"
    "if(v_e.x>0.){vec2 q=abs(v_uv)-v_e.xy+v_e.z;float d=length(max(q,0.))+min(max(q.x,q.y),0.)-v_e.z;float "
    "a=clamp(.5-d*u_s,0.,1.);if(v_e.w>0.)a*=clamp(.5+(d+v_e.w)*u_s,0.,1.);gl_FragColor=vec4(v_c.rgb,v_c.a*a);}"
    "else if(v_e.x<-2.5){vec2 q=abs(v_uv-.5)*2.*v_e.yz-v_e.yz+v_e.w;float "
    "d=length(max(q,0.))+min(max(q.x,q.y),0.)-v_e.w;gl_FragColor=texture2D(u_t,v_uv)*v_c.a*(v_e.w>0.?clamp(.5-d*u_s,0.,1.):1.);}"
    "else if(v_e.x<-1.5)gl_FragColor=vec4(v_c.rgb,v_c.a*texture2D(u_t,v_uv).a);else gl_FragColor=texture2D(u_t,v_uv)*v_c;}";

static GLuint compile_shader(GLenum t, const char *s) {
  GLuint g = GL(glCreateShader)(t);
  GL(glShaderSource)(g, 1, &s, NULL);
  GL(glCompileShader)(g);
  GLint on_dpad;
  GL(glGetShaderiv)(g, GL_COMPILE_STATUS, &on_dpad);
  if (!on_dpad) {
    char b[512];
    GL(glGetShaderInfoLog)(g, 512, NULL, b);
    log_line("shader: %s", b);
  }
  return g;
}

// ---- dokular
typedef struct {
  char path[300];
  Tex d;
  time_t mt;
} TexEntry;
static TexEntry tex_cache[256];
static int tex_count;
static Tex tex_make(const unsigned char *px, int g, int y, bool mip) {
  Tex d = {0, g, y};
  flush_batch();
  GL(glGenTextures)(1, &d.id);
  GL(glBindTexture)(GL_TEXTURE_2D, d.id);
  cur_tex = d.id;
  GL(glPixelStorei)(GL_UNPACK_ALIGNMENT, 4);
  GL(glTexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA, g, y, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
  if (mip) GL(glGenerateMipmap)(GL_TEXTURE_2D);
  GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mip ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
  GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  return d;
}
void tex_forget(const char *path) {
  for (int i = 0; i < tex_count; i++)
    if (!strcmp(tex_cache[i].path, path)) {
      flush_batch();
      if (tex_cache[i].d.id) GL(glDeleteTextures)(1, &tex_cache[i].d.id);
      tex_cache[i] = tex_cache[--tex_count];
      cur_tex = 0;
      return;
    }
}
void tex_retry_missing(void) {
  for (int i = tex_count - 1; i >= 0; i--)
    if (!tex_cache[i].d.id) tex_cache[i] = tex_cache[--tex_count];
}
Tex tex(const char *path) {
  Tex empty = {0};
  if (!path || !*path) return empty;
  for (int i = 0; i < tex_count; i++)
    if (!strcmp(tex_cache[i].path, path)) return tex_cache[i].d;
  if (tex_count == 256)
    for (int i = 0; i < 64; i++) tex_forget(tex_cache[40].path);
  TexEntry *k = &tex_cache[tex_count++];
  memset(k, 0, sizeof *k);
  snprintf(k->path, sizeof k->path, "%s", path);
  int g, y, n;
  unsigned char *px = stbi_load(path, &g, &y, &n, 4);
  if (px) { // saydam kenarlarda koyu hale olmasin: tam saydam piksellerin rengi beyaz kabul edilir
    k->d = tex_make(px, g, y, true);
    stbi_image_free(px);
  }
  return k->d;
}
Tex asset(const char *name_) {
  static char b[400];
  const char *t = getenv("FRIENDS_THEME");
  snprintf(b, sizeof b, "%s/assets/%s.png", t ? t : "/storage/roms/themes/frieNDS", name_);
  return tex(b);
}

// ---- yazi
typedef struct {
  unsigned thumb;
  short size;
  bool bold;
  short x, y, g, yk;
  float ox, oy, ileri;
} Glyph;
static struct {
  unsigned char *v;
  stbtt_fontinfo f;
  bool on_dpad;
} fonts[2];
static Glyph glyphs[2048];
static int glyph_count;
static GLuint atlas_tex;
static int ax, ay, as;
static void font_open(int i) {
  if (fonts[i].v) return;
  char b[400];
  const char *t = getenv("FRIENDS_THEME");
  snprintf(b, sizeof b, "%s/fonts/%s.ttf", t ? t : "/storage/roms/themes/frieNDS", i ? "Bold" : "Medium");
  int fd = open(b, O_RDONLY);
  struct stat s;
  if (fd < 0 || fstat(fd, &s)) {
    if (fd >= 0) close(fd);
    return;
  }
  fonts[i].v = malloc(s.st_size);
  if (read(fd, fonts[i].v, s.st_size) == s.st_size) fonts[i].on_dpad = stbtt_InitFont(&fonts[i].f, fonts[i].v, 0);
  close(fd);
}
static unsigned utf8_next(const char **s) {
  const unsigned char *p = (const void *)*s;
  unsigned c = *p++;
  int n = c < 0x80 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
  if (n) c &= 0x3F >> n;
  while (n-- && (*p & 0xC0) == 0x80) c = c << 6 | (*p++ & 0x3F);
  *s = (const char *)p;
  return c;
}
static Glyph *glyph_get(unsigned thumb, float size, bool bold) {
  int b = lroundf(size * scale), fi = bold;
  for (int i = 0; i < glyph_count; i++)
    if (glyphs[i].thumb == thumb && glyphs[i].size == b && glyphs[i].bold == bold) return &glyphs[i];
  font_open(fi);
  if (!fonts[fi].on_dpad) return NULL;
  if (glyph_count == 2048 || !atlas_tex)
  atlas_reset:
  {
    flush_batch();
    if (!atlas_tex) {
      GL(glGenTextures)(1, &atlas_tex);
      GL(glBindTexture)(GL_TEXTURE_2D, atlas_tex);
      cur_tex = atlas_tex;
      unsigned char *z = calloc(1024, 1024);
      GL(glPixelStorei)(GL_UNPACK_ALIGNMENT, 1);
      GL(glTexImage2D)(GL_TEXTURE_2D, 0, GL_ALPHA, 1024, 1024, 0, GL_ALPHA, GL_UNSIGNED_BYTE, z);
      free(z);
      GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glyph_count = 0;
    ax = ay = 1;
    as = 0;
  }
  stbtt_fontinfo *f = &fonts[fi].f;
  float s = stbtt_ScaleForMappingEmToPixels(f, b);
  int gi = stbtt_FindGlyphIndex(f, thumb), il, sb, x0, y0, x1, y1;
  if (!gi && thumb > 32) gi = stbtt_FindGlyphIndex(f, '?');
  stbtt_GetGlyphHMetrics(f, gi, &il, &sb);
  stbtt_GetGlyphBitmapBox(f, gi, s, s, &x0, &y0, &x1, &y1);
  int g = x1 - x0, y = y1 - y0;
  if (ax + g + 2 > 1024) {
    ax = 1;
    ay += as + 2;
    as = 0;
  }
  if (ay + y + 2 > 1024) goto atlas_reset;
  if (g > 0 && y > 0) {
    unsigned char *px = malloc(g * y);
    stbtt_MakeGlyphBitmap(f, px, g, y, g, s, s, gi);
    flush_batch();
    GL(glBindTexture)(GL_TEXTURE_2D, atlas_tex);
    cur_tex = atlas_tex;
    GL(glPixelStorei)(GL_UNPACK_ALIGNMENT, 1);
    GL(glTexSubImage2D)(GL_TEXTURE_2D, 0, ax, ay, g, y, GL_ALPHA, GL_UNSIGNED_BYTE, px);
    free(px);
  }
  Glyph h = {thumb, b, bold, ax, ay, g, y, x0, y0, il * s};
  ax += g + 2;
  if (y > as) as = y;
  glyphs[glyph_count] = h;
  return &glyphs[glyph_count++];
}

// ---- toplu cizim
void flush_batch(void) {
  if (!vert_count) return;
  GL(glBufferData)(GL_ARRAY_BUFFER, vert_count * sizeof(Vertex), verts, GL_STREAM_DRAW);
  GL(glDrawArrays)(GL_TRIANGLES, 0, vert_count);
  vert_count = 0;
}
static void tex_bind(GLuint t) {
  if (t != cur_tex) {
    flush_batch();
    GL(glBindTexture)(GL_TEXTURE_2D, t);
    cur_tex = t;
  }
}
static void push_quad(const float p[4][2], const float uv[4][2], const Color c[4], float e0, float e1, float e2, float e3) {
  static const int s[6] = {0, 1, 2, 2, 1, 3};
  if (vert_count + 6 > MAX_VERTS) flush_batch();
  for (int i = 0; i < 6; i++) {
    int k = s[i];
    Vertex *q = &verts[vert_count++];
    q->x = p[k][0] + KX;
    q->y = p[k][1] + KY;
    q->u = uv[k][0];
    q->v = uv[k][1];
    q->c[0] = c[k] >> 24;
    q->c[1] = c[k] >> 16;
    q->c[2] = c[k] >> 8;
    q->c[3] = c[k];
    q->e[0] = e0;
    q->e[1] = e1;
    q->e[2] = e2;
    q->e[3] = e3;
  }
}
void box2(float x, float y, float g, float yk, float r, Color a, Color b, float border, Color kr) {
  float hg = g / 2, hy = yk / 2, o = 1 / scale;
  r = fminf(r, fminf(hg, hy));
  if (r < .01f) r = .01f;
  float p[4][2] = {{x - o, y - o}, {x + g + o, y - o}, {x - o, y + yk + o}, {x + g + o, y + yk + o}},
        uv[4][2] = {{-hg - o, -hy - o}, {hg + o, -hy - o}, {-hg - o, hy + o}, {hg + o, hy + o}};
  Color c[4] = {a, a, b, b};
  if ((a & 255) || (b & 255)) push_quad(p, uv, c, hg, hy, r, 0);
  if (border > 0) {
    Color k[4] = {kr, kr, kr, kr};
    push_quad(p, uv, k, hg, hy, r, border);
  }
}
void box(float x, float y, float g, float yk, float r, Color a) { box2(x, y, g, yk, r, a, a, 0, 0); }
void draw_tex_uv(Tex d, float x, float y, float g, float yk, float u0, float v0, float u1, float v1, Color c) {
  if (!d.id) return;
  tex_bind(d.id);
  float p[4][2] = {{x, y}, {x + g, y}, {x, y + yk}, {x + g, y + yk}}, uv[4][2] = {{u0, v0}, {u1, v0}, {u0, v1}, {u1, v1}};
  Color k[4] = {c, c, c, c};
  push_quad(p, uv, k, -1, 0, 0, 0);
}
void draw_tex(Tex d, float x, float y, float g, float yk, Color c) { draw_tex_uv(d, x, y, g, yk, 0, 0, 1, 1, c); }
// (cx,cy) merkezli; ox,oy merkeze gore kayma; daralt: yatay kisalma (yaw)
void draw_rotated(Tex d, float cx, float cy, float g, float yk, float angle, float squeeze, float ox, float oy, Color c,
                  const float *t) {
  if (!d.id) return;
  tex_bind(d.id);
  float co = cosf(angle), si = sinf(angle), p[4][2];
  for (int i = 0; i < 4; i++) {
    float lx = (ox + (i & 1 ? g : -g) / 2) * squeeze, ly = oy + (i & 2 ? yk : -yk) / 2;
    p[i][0] = cx + lx * co - ly * si;
    p[i][1] = cy + lx * si + ly * co;
  }
  static const float full_uv[4] = {0, 0, 1, 1};
  if (!t) t = full_uv;
  float uv[4][2] = {{t[0], t[1]}, {t[2], t[1]}, {t[0], t[3]}, {t[2], t[3]}};
  Color k[4] = {c, c, c, c};
  push_quad(p, uv, k, -1, 0, 0, 0);
}
float text_width(const char *s, float size, bool bold) {
  float g = 0;
  while (*s) {
    Glyph *h = glyph_get(utf8_next(&s), size, bold);
    if (h) g += h->ileri;
  }
  return g / scale;
}
float draw_text(float x, float y, const char *s, float size, Color c, int align_, bool bold, float en) {
  if (!s || !*s) return 0;
  char b[512];
  float g = text_width(s, size, bold);
  if (en > 0 && g > en) { // sigmiyorsa uc nokta
    snprintf(b, sizeof b - 4, "%s", s);
    int n = strlen(b);
    const float u = text_width("…", size, bold);
    while (n > 0 && text_width(b, size, bold) + u > en) {
      do n--;
      while (n > 0 && (b[n] & 0xC0) == 0x80);
      b[n] = 0;
    }
    strcat(b, "…");
    s = b;
    g = text_width(s, size, bold);
  }
  if (align_ == CENTER) x -= g / 2;
  else if (align_ == RIGHT) x -= g;
  float px = roundf((x + KX) * scale) / scale - KX, py = roundf((y + size * .35f + KY) * scale) / scale - KY;
  while (*s) {
    Glyph *h = glyph_get(utf8_next(&s), size, bold);
    if (!h) continue;
    if (h->g) {
      tex_bind(atlas_tex);
      float X = px + roundf(h->ox) / scale, Y = py + h->oy / scale, G = h->g / scale, KEY_H = h->yk / scale, k = 1 / 1024.f;
      float p[4][2] = {{X, Y}, {X + G, Y}, {X, Y + KEY_H}, {X + G, Y + KEY_H}},
            uv[4][2] = {{h->x * k, h->y * k},
                        {(h->x + h->g) * k, h->y * k},
                        {h->x * k, (h->y + h->yk) * k},
                        {(h->x + h->g) * k, (h->y + h->yk) * k}};
      Color r[4] = {c, c, c, c};
      push_quad(p, uv, r, -2, 0, 0, 0);
    }
    px += roundf(h->ileri) / scale;
  }
  return g;
}
int draw_text_wrapped(float x, float y, const char *s, float size, Color c, int align_, bool bold, float g, int max_lines) {
  char b[1024], seconds[1024];
  snprintf(b, sizeof b, "%s", s);
  int n = 0;
  *seconds = 0;
  char *sk, *k = strtok_r(b, " \n", &sk);
  while (k) {
    char d[1024];
    snprintf(d, sizeof d, "%s%s%s", seconds, *seconds ? " " : "", k);
    if (*seconds && text_width(d, size, bold) > g) {
      if (n == max_lines - 1) {
        snprintf(seconds, sizeof seconds, "%s …", d);
        draw_text(x, y + n * size * 1.25f, seconds, size, c, align_, bold, g);
        return n + 1;
      }
      draw_text(x, y + n++ * size * 1.25f, seconds, size, c, align_, bold, g);
      snprintf(seconds, sizeof seconds, "%s", k);
    } else snprintf(seconds, sizeof seconds, "%s", d);
    k = strtok_r(NULL, " \n", &sk);
  }
  if (*seconds) draw_text(x, y + n++ * size * 1.25f, seconds, size, c, align_, bold, g);
  return n;
}
Color fade(Color c, float a) { return (c & ~255u) | (unsigned)lroundf((c & 255) * CLAMP(a, 0.f, 1.f)); }

// ---- paneller
void update_layout(SDL_Window *w) {
  SDL_GetWindowSize(w, &PG, &PY);
  single_panel = false;
  if (PY > PG * 1.2f) {
    P[TOP].x = P[TOP].y = P[BOTTOM].x = 0;
    P[TOP].g = P[BOTTOM].g = PG;
    P[TOP].yk = P[BOTTOM].yk = P[BOTTOM].y = PY / 2;
  } else if (PG > PY * 2.2f) {
    P[TOP].x = P[TOP].y = P[BOTTOM].y = 0;
    P[TOP].g = P[BOTTOM].g = P[BOTTOM].x = PG / 3;
    P[TOP].yk = P[BOTTOM].yk = PY;
  } else {
    single_panel = true;
    P[BOTTOM].x = P[BOTTOM].y = 0;
    P[BOTTOM].g = PG;
    P[BOTTOM].yk = PY;
    P[TOP] = P[BOTTOM];
  }
  scale = P[BOTTOM].g / 640.f;
}
void panel(int p) {
  flush_batch();
  KX = KY = 0;
  GL(glViewport)(P[p].x, PY - P[p].y - P[p].yk, P[p].g, P[p].yk);
  GL(glScissor)(P[p].x, PY - P[p].y - P[p].yk, P[p].g, P[p].yk);
  GL(glEnable)(GL_SCISSOR_TEST);
  clip(0, 0, -p - 1, 0);
}
static int cur_panel;
void clip(float x, float y, float g, float yk) {
  if (g < 0) {
    cur_panel = -(int)g - 1;
    return;
  }
  flush_batch();
  x += KX;
  y += KY;
  float s = P[cur_panel].g / 640.f, t = P[cur_panel].yk / 480.f;
  float x1 = CLAMP(x + g, 0, 640), y1 = CLAMP(y + yk, 0, 480);
  x = CLAMP(x, 0, 640);
  y = CLAMP(y, 0, 480);
  GL(glScissor)(P[cur_panel].x + lroundf(x * s), PY - P[cur_panel].y - lroundf(y1 * t), lroundf((x1 - x) * s),
                lroundf((y1 - y) * t));
}
void clip_reset(void) {
  flush_batch();
  int p = cur_panel;
  GL(glScissor)(P[p].x, PY - P[p].y - P[p].yk, P[p].g, P[p].yk);
}
void panel_offset(float dx, float dy) {
  KX = dx;
  KY = dy;
}
bool panel_hit(int px, int py, int *p, float *x, float *y) {
  for (int i = BOTTOM; i >= TOP; i--)
    if (!(i == TOP && single_panel) && px >= P[i].x && px < P[i].x + P[i].g && py >= P[i].y && py < P[i].y + P[i].yk) {
      *p = i;
      *x = (px - P[i].x) * 640.f / P[i].g;
      *y = (py - P[i].y) * 480.f / P[i].yk;
      return true;
    }
  return false;
}

// ---- ES cerceve yakalama
static void capture_prepare(void) {
  GLint o;
  GL(glGetIntegerv)(GL_TEXTURE_BINDING_2D, &o);
  if (!capture_tex) {
    GL(glGenTextures)(1, &capture_tex);
    capture_w = 0;
  }
  if (capture_w != PG || capture_h != PY) {
    GL(glBindTexture)(GL_TEXTURE_2D, capture_tex);
    GL(glTexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA, PG, PY, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    capture_w = PG;
    capture_h = PY;
    GL(glBindTexture)(GL_TEXTURE_2D, o);
  }
}
static void check_context(void);
void capture_frame(void) {
  check_context();
  GLint o, b;
  GL(glActiveTexture)(GL_TEXTURE0);
  GL(glGetIntegerv)(GL_TEXTURE_BINDING_2D, &o);
  GL(glGetIntegerv)(GL_FRAMEBUFFER_BINDING, &b);
  if (b) GL(glBindFramebuffer)(GL_FRAMEBUFFER, 0);
  capture_prepare();
  GL(glBindTexture)(GL_TEXTURE_2D, capture_tex);
  GL(glCopyTexSubImage2D)(GL_TEXTURE_2D, 0, 0, 0, 0, 0, PG, PY);
  GL(glBindTexture)(GL_TEXTURE_2D, o);
  if (b) GL(glBindFramebuffer)(GL_FRAMEBUFFER, b);
  cur_tex = 0;
}
void draw_captured(float a) {
  if (!capture_w) return;
  for (int p = TOP; p <= BOTTOM; p++) {
    if (p == TOP && single_panel) continue;
    panel(p);
    Tex d = {capture_tex, PG, PY};
    draw_tex_uv(d, 0, 0, 640, 480, (float)P[p].x / PG, 1 - (float)P[p].y / PY, (float)(P[p].x + P[p].g) / PG,
                1 - (float)(P[p].y + P[p].yk) / PY, 0xFFFFFF00 | (int)(a * 255));
  }
}
// ES'nin yazi penceresi tuvalin ortasindadir (iki ekranin arasinda); ortasini alip ust ekrana yansitir
void draw_captured_popup(void) {
  float g = PY > PG ? PG * .62f : P[TOP].g * 1.62f, yk = g * .75f;
  if (yk > PY) yk = PY;
  Tex d = {capture_tex, PG, PY};
  float x0 = (PG - g) / 2 / PG, y0 = 1 - (PY - yk) / 2 / PY, h = 640 * yk / g;
  draw_tex_uv(d, 0, (480 - h) / 2, 640, h, x0, y0, x0 + g / PG, y0 - yk / PY, 0xFFFFFFFF);
}
int read_pixel(int p, float x, float y) {
  unsigned char c[4] = {0};
  GLint b;
  check_context();
  GL(glGetIntegerv)(GL_FRAMEBUFFER_BINDING, &b);
  if (b) return 0;
  GL(glReadPixels)(P[p].x + (int)(x * scale), PY - 1 - (P[p].y + (int)(y * scale)), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, c);
  return c[0] << 16 | c[1] << 8 | c[2];
}

// ---- durum saklama
static struct {
  GLint prog, vao, ab, at, tex, vp[4], sc[4], sRGB, dRGB, sA, dA, fb, ua;
  GLboolean bl, st, dt, scis, cull;
} D;
static void check_context(void) {
  void *c = SDL_GL_GetCurrentContext();
  if (c == gl_context) return;
#define X(r, n, a) p_##n = (void *)SDL_GL_GetProcAddress(#n);
  GLF(X)
#undef X
  gl_context = c;
  avatar3d_forget();
  tex_count = glyph_count = vert_count = 0;
  atlas_tex = capture_tex = prog = vbo = vao = cur_tex = 0;
  capture_w = 0;
}
void gfx_rebind(void) {
  GL(glUseProgram)(prog);
  if (vao) GL(glBindVertexArray)(vao);
  GL(glBindBuffer)(GL_ARRAY_BUFFER, vbo);
  for (int i = 0; i < 4; i++) GL(glEnableVertexAttribArray)(i);
  GL(glVertexAttribPointer)(0, 2, GL_FLOAT, 0, sizeof(Vertex), (void *)0);
  GL(glVertexAttribPointer)(1, 2, GL_FLOAT, 0, sizeof(Vertex), (void *)8);
  GL(glVertexAttribPointer)(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(Vertex), (void *)16);
  GL(glVertexAttribPointer)(3, 4, GL_FLOAT, 0, sizeof(Vertex), (void *)20);
  GL(glUniform1f)(u_s, scale);
  GL(glDisable)(GL_STENCIL_TEST);
  GL(glDisable)(GL_DEPTH_TEST);
  GL(glDisable)(GL_CULL_FACE);
  GL(glEnable)(GL_BLEND);
  GL(glBlendFuncSeparate)(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  GL(glColorMask)(1, 1, 1, 1);
  cur_tex = 0;
}
bool gfx_begin(SDL_Window *w) {
  check_context();
  update_layout(w);
  if (!p_glUseProgram) return false;
  GL(glGetIntegerv)(GL_CURRENT_PROGRAM, &D.prog);
  GL(glGetIntegerv)(GL_ARRAY_BUFFER_BINDING, &D.ab);
  GL(glGetIntegerv)(GL_ACTIVE_TEXTURE, &D.at);
  GL(glActiveTexture)(GL_TEXTURE0);
  GL(glGetIntegerv)(GL_TEXTURE_BINDING_2D, &D.tex);
  if (p_glBindVertexArray) GL(glGetIntegerv)(0x85B5, &D.vao);
  GL(glGetIntegerv)(GL_VIEWPORT, D.vp);
  GL(glGetIntegerv)(GL_SCISSOR_BOX, D.sc);
  GL(glGetIntegerv)(GL_BLEND_SRC_RGB, &D.sRGB);
  GL(glGetIntegerv)(GL_BLEND_DST_RGB, &D.dRGB);
  GL(glGetIntegerv)(GL_BLEND_SRC_ALPHA, &D.sA);
  GL(glGetIntegerv)(GL_BLEND_DST_ALPHA, &D.dA);
  GL(glGetIntegerv)(GL_FRAMEBUFFER_BINDING, &D.fb);
  GL(glGetIntegerv)(GL_UNPACK_ALIGNMENT, &D.ua);
  D.bl = GL(glIsEnabled)(GL_BLEND);
  D.st = GL(glIsEnabled)(GL_STENCIL_TEST);
  D.dt = GL(glIsEnabled)(GL_DEPTH_TEST);
  D.scis = GL(glIsEnabled)(GL_SCISSOR_TEST);
  D.cull = GL(glIsEnabled)(GL_CULL_FACE);
  if (!prog) {
    prog = GL(glCreateProgram)();
    GL(glAttachShader)(prog, compile_shader(GL_VERTEX_SHADER, VS));
    GL(glAttachShader)(prog, compile_shader(GL_FRAGMENT_SHADER, FS));
    GL(glBindAttribLocation)(prog, 0, "a_p");
    GL(glBindAttribLocation)(prog, 1, "a_uv");
    GL(glBindAttribLocation)(prog, 2, "a_c");
    GL(glBindAttribLocation)(prog, 3, "a_e");
    GL(glLinkProgram)(prog);
    u_s = GL(glGetUniformLocation)(prog, "u_s");
    GLint on_dpad;
    GL(glGetProgramiv)(prog, GL_LINK_STATUS, &on_dpad);
    if (!on_dpad) {
      log_line("program baglanamadi");
      return false;
    }
    GL(glGenBuffers)(1, &vbo);
    if (p_glGenVertexArrays) GL(glGenVertexArrays)(1, &vao);
  }
  GL(glBindFramebuffer)(GL_FRAMEBUFFER, 0);
  gfx_rebind();
  cur_tex = 0;
  vert_count = 0;
  KX = KY = 0;
  return true;
}
void gfx_end(void) {
  flush_batch();
#define AC(b, k) (b ? GL(glEnable) : GL(glDisable))(k)
  GL(glUseProgram)(D.prog);
  if (vao) GL(glBindVertexArray)(D.vao);
  GL(glBindBuffer)(GL_ARRAY_BUFFER, D.ab);
  GL(glBindTexture)(GL_TEXTURE_2D, D.tex);
  GL(glActiveTexture)(D.at);
  GL(glViewport)(D.vp[0], D.vp[1], D.vp[2], D.vp[3]);
  GL(glScissor)(D.sc[0], D.sc[1], D.sc[2], D.sc[3]);
  GL(glBlendFuncSeparate)(D.sRGB, D.dRGB, D.sA, D.dA);
  GL(glBindFramebuffer)(GL_FRAMEBUFFER, D.fb);
  GL(glPixelStorei)(GL_UNPACK_ALIGNMENT, D.ua);
  AC(D.bl, GL_BLEND);
  AC(D.st, GL_STENCIL_TEST);
  AC(D.dt, GL_DEPTH_TEST);
  AC(D.scis, GL_SCISSOR_TEST);
  AC(D.cull, GL_CULL_FACE);
}
void gfx_release(void) {
  avatar3d_release();
  for (int i = 0; i < tex_count; i++)
    if (tex_cache[i].d.id) GL(glDeleteTextures)(1, &tex_cache[i].d.id);
  tex_count = 0;
  if (atlas_tex) GL(glDeleteTextures)(1, &atlas_tex);
  atlas_tex = 0;
  glyph_count = 0;
  cur_tex = 0;
}

// Saydam arka planli (onceden carpilmis) doku; r > 0 ise koseleri yuvarlar
void draw_premult(Tex d, float x, float y, float w, float h, float r, float alpha) {
  if (!d.id) return;
  flush_batch();
  GL(glBlendFuncSeparate)(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  tex_bind(d.id);
  float p[4][2] = {{x, y}, {x + w, y}, {x, y + h}, {x + w, y + h}}, uv[4][2] = {{0, 1}, {1, 1}, {0, 0}, {1, 0}};
  Color k = fade(0xFFFFFFFF, alpha), c[4] = {k, k, k, k};
  push_quad(p, uv, c, -3, w / 2, h / 2, r);
  flush_batch();
  GL(glBlendFuncSeparate)(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}

// ---- dosyaya cizim
bool render_to_file(const char *path, int g, int y, bool premult, void (*f)(void)) {
  GLuint fb, t;
  unsigned char *px = malloc(g * y * 4), *row_tmp = malloc(g * 4);
  flush_batch();
  GL(glGenTextures)(1, &t);
  GL(glBindTexture)(GL_TEXTURE_2D, t);
  GL(glTexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA, g, y, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
  GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  cur_tex = t;
  GL(glGenFramebuffers)(1, &fb);
  GL(glBindFramebuffer)(GL_FRAMEBUFFER, fb);
  GL(glFramebufferTexture2D)(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
  GL(glDisable)(GL_SCISSOR_TEST);
  GL(glViewport)(0, 0, 640 * scale, 480 * scale);
  GL(glClearColor)(!premult, !premult, !premult, 0);
  GL(glClear)(GL_COLOR_BUFFER_BIT);
  KX = 0;
  KY = 480 - y / scale;
  f();
  flush_batch();
  KY = 0;
  GL(glReadPixels)(0, 0, g, y, GL_RGBA, GL_UNSIGNED_BYTE, px);
  if (premult)
    for (int i = 0; i < g * y * 4; i += 4)
      for (int k = 0; k < 3; k++) px[i + k] = px[i + 3] ? SDL_min(255, px[i + k] * 255 / px[i + 3]) : 255;
  for (int i = 0; i < y / 2; i++) {
    unsigned char *a = px + i * g * 4, *b = px + (y - 1 - i) * g * 4;
    memcpy(row_tmp, a, g * 4);
    memcpy(a, b, g * 4);
    memcpy(b, row_tmp, g * 4);
  }
  GL(glBindFramebuffer)(GL_FRAMEBUFFER, 0);
  GL(glDeleteFramebuffers)(1, &fb);
  GL(glDeleteTextures)(1, &t);
  cur_tex = 0;
  bool on_dpad = stbi_write_png(path, g, y, 4, px, g * 4);
  free(px);
  free(row_tmp);
  return on_dpad;
}
void dump_frame(FILE *f) {
  unsigned char *p = malloc(PG * PY * 4);
  GL(glReadPixels)(0, 0, PG, PY, GL_RGBA, GL_UNSIGNED_BYTE, p);
  fprintf(f, "P6\n%d %d\n255\n", PG, PY);
  for (int y = PY - 1; y >= 0; y--)
    for (int x = 0; x < PG; x++) fwrite(p + (y * PG + x) * 4, 1, 3, f);
  free(p);
}
