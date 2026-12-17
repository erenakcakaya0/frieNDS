// 3D avatar: kemikli, tam boy, bize ait oyuncak figur. Modeller figure/build_models.py ile uretilir.
#include "common.h"
#include "gl.h"

const AvatarOption AVATAR_OPTION[AVATAR_OPTIONS] = {
    {"av_face", "av_face", 4, -1, 0},     {"av_skin", "av_skin", 6, 0, 0},
    {"av_hair", "av_hair", 10, -1, 2},    {"av_haircolor", "av_haircolor", 9, 1, 1},
    {"av_eyes", "av_eyes", 8, -1, 0},     {"av_mouth", "av_mouth", 6, -1, 0},
    {"av_extra", "av_extra", 8, -1, 0},   {"av_accent", "av_accent", 9, 2, 3},
    {"av_top", "av_top", 6, -1, 3},       {"av_topcolor", "av_topcolor", 9, 2, 0},
    {"av_bottom", "av_bottom", 3, -1, 0}, {"av_bottomcolor", "av_bottomcolor", 9, 2, 7},
    {"av_shoes", "av_shoes", 9, 2, 4},    {"av_height", "av_height", 5, -1, 2},
    {"av_build", "av_build", 5, -1, 2},   {"av_back", "av_back", 9, 3, 0}};
enum {
  FACE,
  SKIN,
  HAIR,
  HAIRCOLOR,
  EYES,
  MOUTH,
  EXTRA,
  ACCENT,
  TOPS,
  TOPCOLOR,
  BOTTOMS,
  BOTTOMCOLOR,
  SHOES,
  HEIGHT,
  BUILD,
  BACK
};
static const Color PAL_SKIN[] = {0xFFD9B8FF, 0xF3C198FF, 0xDBA173FF, 0xB87A4EFF, 0x8A5838FF, 0x5E3E2BFF},
                   PAL_HAIR[] = {0x2E2833FF, 0x5E3B28FF, 0xA8532EFF, 0xDCA54AFF, 0xEFE0BEFF,
                                 0x9AA1ACFF, 0x7A57D1FF, 0xE0518FFF, 0x2C9FB5FF},
                   PAL_CLOTH[] = {0x12A9BFFF, 0x2F80E4FF, 0x7F59D4FF, 0xE5568FFF, 0xDC3D3DFF,
                                  0xEC8022FF, 0x3DA553FF, 0x434B57FF, 0xF2F3F5FF},
                   PAL_BACK[] = {0xBFE6ECFF, 0xCADDF7FF, 0xDDD2F5FF, 0xF6D3E2FF, 0xF7D0CDFF,
                                 0xFBE3CCFF, 0xD6EED9FF, 0xDDE1E6FF, 0x3A3F47FF};
const Color *avatar_palette(int kind, int *n) {
  static const Color *const P[] = {PAL_SKIN, PAL_HAIR, PAL_CLOTH, PAL_BACK};
  *n = kind ? 9 : 6;
  return P[kind];
}
Color avatar_backdrop(const AvatarLook *look) { return PAL_BACK[look->v[BACK]]; }
AvatarLook avatar_mine(void) {
  AvatarLook l;
  for (int i = 0; i < AVATAR_OPTIONS; i++)
    l.v[i] = CLAMP(get_int(AVATAR_OPTION[i].key, AVATAR_OPTION[i].initial), 0, AVATAR_OPTION[i].count - 1);
  return l;
}
void avatar_random(void) {
  srand(SDL_GetTicks());
  for (int i = 0; i < AVATAR_OPTIONS; i++) set_int(AVATAR_OPTION[i].key, rand() / 7 % AVATAR_OPTION[i].count);
}

// ---- avatar kodu: butun secimler tek sayida, sondaki harf saglama
static const char ALPHABET[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
static int code_check(unsigned long long n) {
  int c = 7;
  for (int i = 0; i < 9; i++, n >>= 5) c = (c * 11 + (n & 31)) % 31;
  return c;
}
void avatar_code(const AvatarLook *look, char out[16]) {
  unsigned long long n = 0;
  for (int i = 0; i < AVATAR_OPTIONS; i++) n = n * AVATAR_OPTION[i].count + look->v[i];
  char c[10];
  for (int i = 0; i < 9; i++) c[i] = ALPHABET[n >> (5 * i) & 31];
  c[9] = ALPHABET[code_check(n)];
  snprintf(out, 16, "AVT-%.5s-%.5s", c, c + 5);
}
bool avatar_from_code(const char *code, AvatarLook *look) {
  unsigned long long n = 0;
  int k = 0, last = 0;
  if (!code || strncmp(code, "AVT-", 4)) return false;
  for (const char *p = code + 4; *p && k < 10; p++) {
    const char *a = strchr(ALPHABET, *p);
    if (!a) continue;
    last = a - ALPHABET;
    if (k < 9) n |= (unsigned long long)last << (5 * k);
    k++;
  }
  if (k != 10 || last != code_check(n)) return false;
  for (int i = AVATAR_OPTIONS - 1; i >= 0; i--) {
    look->v[i] = n % AVATAR_OPTION[i].count;
    n /= AVATAR_OPTION[i].count;
  }
  return n == 0;
}

// ---- matris (sutun oncelikli)
typedef struct {
  float m[16];
} Mat;
static Mat mat_mul(Mat a, Mat b) {
  Mat r;
  for (int c = 0; c < 4; c++)
    for (int i = 0; i < 4; i++) {
      r.m[c * 4 + i] = 0;
      for (int k = 0; k < 4; k++) r.m[c * 4 + i] += a.m[k * 4 + i] * b.m[c * 4 + k];
    }
  return r;
}
static Mat mat_move(float x, float y, float z) { return (Mat){{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1}}; }
static Mat mat_scale(float x, float y, float z) { return (Mat){{x, 0, 0, 0, 0, y, 0, 0, 0, 0, z, 0, 0, 0, 0, 1}}; }
static Mat mat_turn(const float r[3]) { // once z, sonra x, sonra y
  float a = cosf(r[0]), b = sinf(r[0]), c = cosf(r[1]), d = sinf(r[1]), e = cosf(r[2]), f = sinf(r[2]);
  Mat x = {{1, 0, 0, 0, 0, a, b, 0, 0, -b, a, 0, 0, 0, 0, 1}}, y = {{c, 0, -d, 0, 0, 1, 0, 0, d, 0, c, 0, 0, 0, 0, 1}},
      z = {{e, f, 0, 0, -f, e, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
  return mat_mul(y, mat_mul(x, z));
}
static void mat_apply(const Mat *m, const float p[3], float o[3]) {
  for (int i = 0; i < 3; i++) o[i] = m->m[i] * p[0] + m->m[4 + i] * p[1] + m->m[8 + i] * p[2] + m->m[12 + i];
}

// ---- iskelet
enum { HIPS, CHEST, HEAD, ARM_L, FORE_L, ARM_R, FORE_R, LEG_L, SHIN_L, LEG_R, SHIN_R, BONES };
static const signed char PARENT[BONES] = {-1, HIPS, CHEST, CHEST, ARM_L, CHEST, ARM_R, HIPS, LEG_L, HIPS, LEG_R};
static const float JOINT[BONES][3] = {{0, .58f, 0},         {0, .68f, 0},        {0, 1.17f, -.01f},    {.215f, 1.035f, 0},
                                      {.375f, .905f, 0},    {-.215f, 1.035f, 0}, {-.375f, .905f, 0},   {.105f, .56f, 0},
                                      {.115f, .33f, .005f}, {-.105f, .56f, 0},   {-.115f, .33f, .005f}};
typedef struct {
  float turn[BONES][3], lift, squash;
} Pose;
static float ease(float a, float b, float x) {
  x = CLAMP((x - a) / (b - a), 0.f, 1.f);
  return x * x * (3 - 2 * x);
}
static Pose make_pose(AvatarMove move, double s, double t) {
  Pose p;
  memset(&p, 0, sizeof p);
  float breath = sinf(t * 2.1f), w = 0;
  p.squash = 1 + .006f * breath;
  p.turn[CHEST][0] = .012f * breath;
  p.turn[HEAD][0] = .03f * sinf(t * 1.05f + 1);
  p.turn[HEAD][1] = .10f * sinf(t * .53f);
  p.turn[HEAD][2] = .035f * sinf(t * .71f);
  for (int k = 0; k < 2; k++) { // kollar yanda; dinlenmede hafifce sallanir
    float side = k ? -1 : 1, *a = p.turn[k ? ARM_R : ARM_L], *f = p.turn[k ? FORE_R : FORE_L];
    a[2] = side * (-.66f + .015f * breath);
    a[0] = .05f * sinf(t * 1.05f + k * 2);
    f[2] = side * .10f;
    f[0] = -.22f;
  }
  if (move == MOVE_WAVE) {
    w = ease(0, .35f, s) * (1 - ease(2.1f, 2.6f, s));
    p.turn[ARM_R][2] = p.turn[ARM_R][2] * (1 - w) - .62f * w;
    p.turn[FORE_R][2] = p.turn[FORE_R][2] * (1 - w) + (-1.02f + .36f * sinf(s * 11)) * w;
    p.turn[FORE_R][0] *= 1 - w;
    p.turn[HEAD][2] += .10f * w;
    p.turn[CHEST][2] += .04f * w;
  } else if (move == MOVE_HOP || move == MOVE_CHEER) {
    float n = move == MOVE_HOP ? 1 : 2, d = .46f, k = s / d, jump = k < n ? fabsf(sinf(M_PI * k)) : 0;
    p.lift = jump * (move == MOVE_HOP ? .07f : .12f);
    if (k < n + .5f) p.squash *= 1 - .05f * (1 - ease(0, .35f, jump)) * (k < n ? 1 : 1 - (k - n) * 2);
    w = move == MOVE_CHEER ? ease(0, .2f, s) * (1 - ease(.95f, 1.35f, s)) : .25f * jump;
    for (int side = 1; side >= -1; side -= 2) {
      float *a = p.turn[side > 0 ? ARM_L : ARM_R], *f = p.turn[side > 0 ? FORE_L : FORE_R];
      a[2] = a[2] * (1 - w) + side * 1.45f * w;
      f[2] = f[2] * (1 - w) + side * .35f * w;
    }
    p.turn[LEG_L][0] = p.turn[LEG_R][0] = -.35f * jump;
    p.turn[SHIN_L][0] = p.turn[SHIN_R][0] = .65f * jump;
  }
  return p;
}
static void make_bones(const Pose *p, float height, float build, Mat out[BONES]) {
  Mat chain[BONES], body = mat_scale(build, height * p->squash, build);
  for (int i = 0; i < BONES; i++) {
    const float *j = JOINT[i];
    Mat local = mat_mul(mat_move(j[0], j[1], j[2]), mat_mul(mat_turn(p->turn[i]), mat_move(-j[0], -j[1], -j[2])));
    chain[i] = PARENT[i] < 0 ? local : mat_mul(chain[PARENT[i]], local);
    out[i] = mat_mul(mat_move(0, p->lift, 0), mat_mul(body, chain[i]));
  }
  float neck[3]; // bas boya gore uzamaz, yalniz omuzlarin ustune tasinir
  Mat shoulders = mat_mul(body, chain[CHEST]);
  mat_apply(&shoulders, JOINT[HEAD], neck);
  out[HEAD] = mat_mul(mat_move(neck[0], neck[1] + p->lift, neck[2]),
                      mat_mul(mat_turn(p->turn[HEAD]), mat_move(-JOINT[HEAD][0], -JOINT[HEAD][1], -JOINT[HEAD][2])));
}

// ---- model dosyasi ve golgelendirici
typedef struct {
  char name[12];
  unsigned mat, vtx, idx, count;
} Part;
enum { M_SKIN, M_HAIR, M_TOP, M_TOP2, M_PANTS, M_SHOE, M_WHITE, M_DARK, M_ACCENT, M_GLASS, MATERIALS };
static Part *parts;
static int part_count;
static GLuint prog, vbo, ibo;
static GLint u_cam, u_bones, u_color, u_face, u_blink, u_shine, u_stripe, u_stripe_color, u_uv, u_cut;
static bool failed;
static const char *VS =
    "attribute vec3 a_p;attribute vec2 a_s;attribute vec3 a_n;attribute vec2 a_b;uniform mat4 u_cam;uniform mat4 u_bones[11];"
    "varying vec3 v_n;varying vec3 v_m;varying vec3 v_w;varying float v_ao;varying float v_f;"
    "void main(){vec3 p=a_p*(32767./12000.);mat4 m=u_bones[int(a_b.x+.5)]*(1.-a_s.y)+u_bones[int(a_b.y+.5)]*a_s.y;"
    "vec4 w=m*vec4(p,1.);v_n=mat3(m[0].xyz,m[1].xyz,m[2].xyz)*a_n;v_m=p;v_w=w.xyz;v_ao=a_s.x;v_f=a_n.z;gl_Position=u_cam*w;}";
static const char *FS =
    "precision highp float;varying vec3 v_n;varying vec3 v_m;varying vec3 v_w;varying float v_ao;varying float v_f;"
    "uniform vec4 u_color;uniform sampler2D u_eyes;uniform sampler2D u_mouth;uniform float u_face;uniform float u_blink;"
    "uniform vec4 u_shine;uniform float u_stripe;uniform vec4 u_stripe_color;uniform vec4 u_uv;uniform float u_cut;"
    "void main(){if(v_m.y>u_cut)discard;vec3 n=normalize(v_n);vec3 c=u_color.rgb;"
    "if(u_stripe>0.){float s=abs(fract(v_m.y*7.6+.12)-.5)*2.;c=mix(c,u_stripe_color.rgb,smoothstep(.48,.54,s));}"
    "if(u_face>.5){vec2 uv=vec2(v_m.x*u_uv.x+.5,(u_uv.z-v_m.y)*u_uv.y);float k=smoothstep(.05,.22,v_f);"
    "vec4 m=texture2D(u_mouth,uv);c=mix(c,m.rgb,m.a*k);vec2 e=uv;if(uv.y>.355)e.y=max(.355,u_uv.w+(uv.y-u_uv.w)/u_blink);"
    "vec4 t=texture2D(u_eyes,e);c=mix(c,t.rgb,t.a*k*step(0.,e.y)*step(e.y,1.));}"
    "vec3 l=normalize(vec3(-.42,.62,.66));float d=dot(n,l)*.5+.5;d=mix(d*d,smoothstep(.30,.62,d),.35);"
    "vec3 sky=mix(vec3(.62,.56,.60),vec3(.80,.86,.95),n.y*.5+.5);vec3 v=vec3(0.,.10,.995);"
    "float rim=pow(1.-max(dot(n,v),0.),3.);vec3 h=normalize(l+v);float s=pow(max(dot(n,h),0.),u_shine.x)*u_shine.y;"
    "float ao=v_ao*v_ao*.55+v_ao*.45;vec3 o=c*(sky*.62*ao+vec3(1.,.965,.92)*d*.66*(.35+.65*ao));"
    "o+=c*rim*.20*ao+vec3(s)*ao;gl_FragColor=vec4(min(o,1.)*u_color.a,u_color.a);}";
static GLuint shader(GLenum kind, const char *src) {
  GLuint s = GL(glCreateShader)(kind);
  GLint ok;
  GL(glShaderSource)(s, 1, &src, NULL);
  GL(glCompileShader)(s);
  GL(glGetShaderiv)(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char b[600];
    GL(glGetShaderInfoLog)(s, sizeof b, NULL, b);
    log_line("avatar shader: %s", b);
    failed = true;
  }
  return s;
}
static bool load_model(void) {
  if (prog) return !failed;
  if (failed) return false;
  char path[400];
  const char *t = getenv("FRIENDS_THEME");
  snprintf(path, sizeof path, "%s/assets/avatar/avatar3d.bin", t ? t : "/storage/roms/themes/frieNDS");
  int fd = open(path, O_RDONLY | O_CLOEXEC);
  struct stat st;
  failed = true;
  if (fd < 0) return false;
  char *b = fstat(fd, &st) ? NULL : malloc(st.st_size);
  long n = b ? read(fd, b, st.st_size) : 0;
  close(fd);
  unsigned h[4];
  if (n > 16) memcpy(h, b, 16);
  if (n <= 16 || memcmp(b, "MAV1", 4) || n != 16 + (long)h[1] * 28 + (long)h[2] * 16 + (long)h[3] * 2) {
    log_line("avatar modeli okunamadi: %s", path);
    free(b);
    return false;
  }
  failed = false;
  part_count = h[1];
  parts = malloc(part_count * sizeof *parts);
  memcpy(parts, b + 16, part_count * 28);
  char *v = b + 16 + part_count * 28;
  GL(glGenBuffers)(1, &vbo);
  GL(glGenBuffers)(1, &ibo);
  GL(glBindBuffer)(GL_ARRAY_BUFFER, vbo);
  GL(glBufferData)(GL_ARRAY_BUFFER, h[2] * 16, v, GL_STATIC_DRAW);
  GL(glBindBuffer)(GL_ELEMENT_ARRAY_BUFFER, ibo);
  GL(glBufferData)(GL_ELEMENT_ARRAY_BUFFER, h[3] * 2, v + h[2] * 16, GL_STATIC_DRAW);
  free(b);
  prog = GL(glCreateProgram)();
  GL(glAttachShader)(prog, shader(GL_VERTEX_SHADER, VS));
  GL(glAttachShader)(prog, shader(GL_FRAGMENT_SHADER, FS));
  static const char *const A[] = {"a_p", "a_s", "a_n", "a_b"};
  for (int i = 0; i < 4; i++) GL(glBindAttribLocation)(prog, i, A[i]);
  GL(glLinkProgram)(prog);
  GLint ok;
  GL(glGetProgramiv)(prog, GL_LINK_STATUS, &ok);
  if (!ok) {
    log_line("avatar programi baglanamadi");
    failed = true;
    return false;
  }
#define U(n) u_##n = GL(glGetUniformLocation)(prog, "u_" #n)
  U(cam), U(bones), U(color), U(face), U(blink), U(shine), U(stripe), U(stripe_color), U(uv), U(cut);
  GL(glUseProgram)(prog);
  GL(glUniform1i)(GL(glGetUniformLocation)(prog, "u_eyes"), 0);
  GL(glUniform1i)(GL(glGetUniformLocation)(prog, "u_mouth"), 1);
  return true;
}

// ---- hedef dokular
static struct {
  GLuint fb, depth;
  Tex color;
} slot_[4];
static bool target(int i, int w, int h) {
  if (slot_[i].fb && slot_[i].color.g == w && slot_[i].color.y == h) return true;
  if (slot_[i].fb) {
    GL(glDeleteFramebuffers)(1, &slot_[i].fb);
    GL(glDeleteRenderbuffers)(1, &slot_[i].depth);
    GL(glDeleteTextures)(1, &slot_[i].color.id);
  }
  GL(glGenTextures)(1, &slot_[i].color.id);
  GL(glBindTexture)(GL_TEXTURE_2D, slot_[i].color.id);
  GL(glTexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
  GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  GL(glGenRenderbuffers)(1, &slot_[i].depth);
  GL(glBindRenderbuffer)(GL_RENDERBUFFER, slot_[i].depth);
  GL(glRenderbufferStorage)(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, w, h);
  GL(glGenFramebuffers)(1, &slot_[i].fb);
  GL(glBindFramebuffer)(GL_FRAMEBUFFER, slot_[i].fb);
  GL(glFramebufferTexture2D)(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, slot_[i].color.id, 0);
  GL(glFramebufferRenderbuffer)(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, slot_[i].depth);
  slot_[i].color.g = w;
  slot_[i].color.y = h;
  if (GL(glCheckFramebufferStatus)(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) return true;
  log_line("avatar hedefi kurulamadi");
  failed = true;
  return false;
}
void avatar3d_forget(void) {
  memset(slot_, 0, sizeof slot_);
  free(parts);
  parts = NULL;
  prog = vbo = ibo = 0;
  failed = false;
}
void avatar3d_release(void) { // baglam kapanmadan once
  for (int i = 0; i < 4; i++)
    if (slot_[i].fb) {
      GL(glDeleteFramebuffers)(1, &slot_[i].fb);
      GL(glDeleteRenderbuffers)(1, &slot_[i].depth);
      GL(glDeleteTextures)(1, &slot_[i].color.id);
    }
  if (vbo) GL(glDeleteBuffers)(1, &vbo);
  if (ibo) GL(glDeleteBuffers)(1, &ibo);
  avatar3d_forget();
}

static void set_color(GLint at, Color c, float alpha) {
  float f[4] = {(c >> 24) / 255.f, (c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f, alpha};
  GL(glUniform4fv)(at, 1, f);
}
static Color mix(Color a, Color b, float t) {
  Color o = 255;
  for (int i = 8; i < 32; i += 8) o |= (Color)lroundf((a >> i & 255) * (1 - t) + (b >> i & 255) * t) << i;
  return o;
}
static void draw_part(const char *name, const Color col[MATERIALS]) {
  static const float SHINE[MATERIALS][2] = {{18, .07f}, {26, .16f}, {10, .03f}, {10, .03f}, {10, .03f},
                                            {40, .22f}, {24, .10f}, {60, .35f}, {30, .14f}, {70, .5f}};
  for (int i = 0; i < part_count; i++) {
    Part *p = &parts[i];
    if (strncmp(p->name, name, 12)) continue;
    const char *o = (const char *)(size_t)(p->vtx * 16);
    set_color(u_color, col[p->mat], p->mat == M_GLASS ? .22f : 1);
    GL(glUniform4fv)(u_shine, 1, (float[4]){SHINE[p->mat][0], SHINE[p->mat][1], 0, 0});
    GL(glVertexAttribPointer)(0, 3, GL_SHORT, 1, 16, o);
    GL(glVertexAttribPointer)(1, 2, GL_UNSIGNED_BYTE, 1, 16, o + 6);
    GL(glVertexAttribPointer)(2, 3, GL_BYTE, 1, 16, o + 8);
    GL(glVertexAttribPointer)(3, 2, GL_UNSIGNED_BYTE, 0, 16, o + 12);
    if (p->mat == M_GLASS) GL(glEnable)(GL_CULL_FACE);
    GL(glDrawElements)(GL_TRIANGLES, p->count, GL_UNSIGNED_SHORT, (void *)(size_t)(p->idx * 2));
    if (p->mat == M_GLASS) GL(glDisable)(GL_CULL_FACE);
  }
}

static Tex render(int slot, const AvatarLook *look, float focus, float w, float h, float yaw, AvatarMove move, double since,
                  double t, Color clear) {
  Tex none = {0};
  GLint fb, vp[4];
  const unsigned char *v = look->v;
  char name[24];
  flush_batch();
  snprintf(name, sizeof name, "avatar/eyes_%d", v[EYES]);
  Tex eyes = asset(name);
  snprintf(name, sizeof name, "avatar/mouth_%d", v[MOUTH]);
  Tex mouth = asset(name);
  GL(glGetIntegerv)(GL_FRAMEBUFFER_BINDING, &fb);
  GL(glGetIntegerv)(GL_VIEWPORT, vp);
  bool clipped = GL(glIsEnabled)(GL_SCISSOR_TEST);
  int pw = lroundf(w * scale * 1.75f), ph = lroundf(h * scale * 1.75f); // buyuk cizilip kucultulur: yumusak kenar
  bool ok = load_model() && target(slot, pw, ph);
  if (ok) {
    GL(glBindFramebuffer)(GL_FRAMEBUFFER, slot_[slot].fb);
    GL(glViewport)(0, 0, pw, ph);
    GL(glDisable)(GL_SCISSOR_TEST);
    GL(glEnable)(GL_DEPTH_TEST);
    GL(glDepthFunc)(GL_LEQUAL);
    GL(glDepthMask)(1);
    float a = (clear & 255) / 255.f;
    GL(glClearColor)((clear >> 24) / 255.f * a, (clear >> 16 & 255) / 255.f * a, (clear >> 8 & 255) / 255.f * a, a);
    GL(glClear)(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    GL(glBlendFuncSeparate)(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    GL(glUseProgram)(prog);
    GL(glBindBuffer)(GL_ARRAY_BUFFER, vbo);
    GL(glBindBuffer)(GL_ELEMENT_ARRAY_BUFFER, ibo);
    GL(glActiveTexture)(GL_TEXTURE1);
    GLint old1;
    GL(glGetIntegerv)(GL_TEXTURE_BINDING_2D, &old1);
    GL(glBindTexture)(GL_TEXTURE_2D, mouth.id);
    GL(glActiveTexture)(GL_TEXTURE0);
    GL(glBindTexture)(GL_TEXTURE_2D, eyes.id);

    static const float H[] = {.82f, .91f, 1, 1.09f, 1.18f}, B[] = {.86f, .93f, 1, 1.10f, 1.22f};
    float height = H[v[HEIGHT]], build = B[v[BUILD]];
    Pose pose = make_pose(move, since, t);
    Mat bones[BONES];
    make_bones(&pose, height, build, bones);
    GL(glUniformMatrix4fv)(u_bones, BONES, 0, bones[0].m);
    // kamera: hafif yukaridan, dar acili
    float cy = 1.10f + (1.10f * height + .35f - 1.10f) * focus, half = 1.24f + (.57f - 1.24f) * focus, dist = 7.2f, near = 4,
          far = 11, pitch = .10f - .05f * focus;
    Mat persp = {{dist / (half * w / h), 0, 0, 0, 0, dist / half, 0, 0, 0, 0, -(far + near) / (far - near), -1, 0, 0,
                  -2 * far * near / (far - near), 0}};
    Mat cam =
        mat_mul(persp, mat_mul(mat_move(0, 0, -dist), mat_mul(mat_turn((float[3]){pitch, 0, 0}),
                                                              mat_mul(mat_move(0, -cy, 0), mat_turn((float[3]){0, yaw, 0})))));
    GL(glUniformMatrix4fv)(u_cam, 1, 0, cam.m);

    float cycle = fmodf(t, 4.3f), blink = cycle < .16f ? fmaxf(.08f, fabsf(cycle - .08f) / .08f) : 1;
    GL(glUniform1f)(u_blink, blink);
    GL(glUniform4fv)(u_uv, 1, (float[4]){1 / .64f, 1 / .64f, 1.80f, .45f});
    Color tc = PAL_CLOTH[v[TOPCOLOR]], col[MATERIALS];
    bool light = v[TOPCOLOR] == 8;
    col[M_SKIN] = PAL_SKIN[v[SKIN]];
    col[M_HAIR] = PAL_HAIR[v[HAIRCOLOR]];
    col[M_TOP] = tc;
    col[M_TOP2] = v[TOPS] == 1 ? (light ? PAL_CLOTH[v[ACCENT]] : 0xF6F3EEFF)
                               : mix(tc, light ? 0x9AA4B2FF : 0x14181FFF, light ? .35f : .30f);
    col[M_PANTS] = PAL_CLOTH[v[BOTTOMCOLOR]];
    col[M_SHOE] = PAL_CLOTH[v[SHOES]];
    col[M_WHITE] = 0xF5F4F2FF;
    col[M_DARK] = 0x343842FF;
    col[M_ACCENT] = PAL_CLOTH[v[ACCENT]];
    col[M_GLASS] = 0xDFF4FFFF;
    set_color(u_stripe_color, col[M_TOP2], 1);
    GL(glUniform1f)(u_cut, 9);
    GL(glUniform1f)(u_stripe, 0);
    GL(glUniform1f)(u_face, 1);
    snprintf(name, sizeof name, "head%d", v[FACE]);
    draw_part(name, col);
    GL(glUniform1f)(u_face, 0);
    draw_part("hand", col);
    bool cap_on = v[EXTRA] == 3;
    if (v[HAIR]) {
      snprintf(name, sizeof name, "hair%d", v[HAIR]);
      GL(glUniform1f)(u_cut, cap_on ? 1.64f : 9); // sapkanin icinde kalan sac cizilmez
      draw_part(name, col);
      GL(glUniform1f)(u_cut, 9);
    }
    if (v[TOPS] == 0 || v[TOPS] >= 4) draw_part("armskin", col);
    GL(glUniform1f)(u_stripe, v[TOPS] == 1);
    snprintf(name, sizeof name, "top%d", v[TOPS]);
    draw_part(name, col); // cizgi yalniz kumasta: yaka ve mansetler zaten ikinci renkte
    GL(glUniform1f)(u_stripe, 0);
    int bottoms = v[TOPS] == 4 ? 3 : v[TOPS] == 5 && v[BOTTOMS] == 2 ? 1 : v[BOTTOMS]; // elbise kendi etegini getirir
    if (bottoms != 0) {
      draw_part("legskin", col);
      draw_part("sock", col);
    }
    if (bottoms < 3) {
      snprintf(name, sizeof name, "bot%d", bottoms);
      draw_part(name, col);
    }
    draw_part("shoe", col);
    if (v[EXTRA]) {
      snprintf(name, sizeof name, "acc%d", v[EXTRA]);
      draw_part(name, col);
    }
    GL(glActiveTexture)(GL_TEXTURE1);
    GL(glBindTexture)(GL_TEXTURE_2D, old1);
    GL(glActiveTexture)(GL_TEXTURE0);
    GL(glDisable)(GL_DEPTH_TEST);
    GL(glBindBuffer)(GL_ELEMENT_ARRAY_BUFFER, 0);
  }
  GL(glBindFramebuffer)(GL_FRAMEBUFFER, fb);
  GL(glViewport)(vp[0], vp[1], vp[2], vp[3]);
  if (clipped) GL(glEnable)(GL_SCISSOR_TEST);
  gfx_rebind();
  if (clipped) GL(glEnable)(GL_SCISSOR_TEST);
  return ok ? slot_[slot].color : none;
}

void avatar_body(int slot, const AvatarLook *look, float x, float y, float w, float h, float yaw, AvatarMove move, double since,
                 float focus) {
  Tex d = render(slot, look, focus, w, h, yaw, move, since, now_sec(), 0);
  float foot = y + h * .942f, r = h * .20f;
  draw_tex(asset("avatar/shadow"), x + w / 2 - r, foot - r * .25f, r * 2, r * .5f, fade(0xFFFFFFFF, 1 - 3 * focus));
  draw_premult(d, x, y, w, h, 0, 1);
}
void avatar_portrait(int slot, const AvatarLook *look, float x, float y, float size) {
  Tex d = render(slot, look, 1, size, size, .22f, MOVE_IDLE, 0, 2, avatar_backdrop(look));
  if (d.id) draw_premult(d, x, y, size, size, size * .16f, 1);
  else box(x, y, size, size, size * .16f, avatar_backdrop(look));
}

static void paint_portrait(void) {
  AvatarLook l = avatar_mine();
  avatar_portrait(3, &l, 0, 0, 160);
}
static void paint_full(void) {
  AvatarLook l = avatar_mine();
  Tex d = render(3, &l, 0, 400, 334, .25f, MOVE_WAVE, 1.15, 2, 0);
  draw_premult(d, 0, -25, 400, 334, 0, 1);
}
static void paint_name(void) { draw_text(0, 17, player_name(), 19, 0xFFFFFFFF, LEFT, true, 190); }
bool avatar_save_images(void) {
  bool a = render_to_file(BASE_DIR "/avatar.png", 160 * scale, 160 * scale, true, paint_portrait),
       b = render_to_file(BASE_DIR "/avatar_full.png", 400 * scale, 292 * scale, true, paint_full);
  return render_to_file(BASE_DIR "/name.png", 192 * scale, 34 * scale, false, paint_name) && a && b;
}
