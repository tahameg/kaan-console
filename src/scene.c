#include "scene.h"
#include "font.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------- GL helpers ---------------- */
/* "@PREC@" in a fragment shader becomes highp where the GPU has it. Some drivers (Mesa) run
 * mediump as real fp16, which overflows on world-space distances and loses grid precision. */
static const char *frag_precision(void) {
  static const char *p;
  if (!p) {
    GLint range[2] = { 0, 0 }, prec = 0;
    glGetShaderPrecisionFormat(GL_FRAGMENT_SHADER, GL_HIGH_FLOAT, range, &prec);
    p = prec > 0 ? "precision highp float;" : "precision mediump float;";
  }
  return p;
}
static GLuint compile(GLenum type, const char *src0) {
  char *src = NULL;
  const char *at = strstr(src0, "@PREC@");
  if (at) {
    const char *pr = frag_precision();
    size_t n = strlen(src0) + strlen(pr) + 1;
    src = malloc(n);
    snprintf(src, n, "%.*s%s%s", (int)(at - src0), src0, pr, at + 6);
  }
  const char *use = src ? src : src0;
  GLuint s = glCreateShader(type);
  glShaderSource(s, 1, &use, NULL);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[2048]; glGetShaderInfoLog(s, sizeof log, NULL, log);
    fprintf(stderr, "shader error:\n%s\n--- source ---\n%s\n", log, use);
    exit(1);
  }
  free(src);
  return s;
}
GLuint gl_program(const char *vs, const char *fs) {
  GLuint p = glCreateProgram();
  glAttachShader(p, compile(GL_VERTEX_SHADER, vs));
  glAttachShader(p, compile(GL_FRAGMENT_SHADER, fs));
  glBindAttribLocation(p, 0, "aPos");
  glBindAttribLocation(p, 1, "aNor");
  glLinkProgram(p);
  GLint ok = 0;
  glGetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) { char log[2048]; glGetProgramInfoLog(p, sizeof log, NULL, log); fprintf(stderr, "link error: %s\n", log); exit(1); }
  return p;
}
#define U(p, name) glGetUniformLocation((p), (name))

/* ---------------- shaders ---------------- */
static const char *VS_MODEL =
  "attribute vec3 aPos; attribute vec3 aNor;\n"
  "uniform mat4 uVP, uModel; uniform mat3 uNorm;\n"
  "varying vec3 vN; varying vec3 vW;\n"
  "void main(){ vec4 w = uModel * vec4(aPos, 1.0); vW = w.xyz; vN = uNorm * aNor; gl_Position = uVP * w; }\n";

static const char *FS_LIT =
  "@PREC@\n"
  "uniform vec3 uColor, uCam, uEmit; uniform float uAlpha, uSpec, uGloss, uEnv;\n"
  "varying vec3 vN; varying vec3 vW;\n"
  "void main(){\n"
  "  vec3 n = normalize(vN); if (!gl_FrontFacing) n = -n;\n"
  "  vec3 v = normalize((uCam - vW) * 0.01);\n"
  "  vec3 L1 = normalize(vec3(0.45, 0.8, 0.55)), L2 = normalize(vec3(-0.8, 0.3, -0.55));\n"
  "  vec3 amb = mix(vec3(0.05, 0.08, 0.13), vec3(0.40, 0.50, 0.64), n.y * 0.5 + 0.5);\n"
  "  vec3 diff = uColor * (amb + max(dot(n, L1), 0.0) * vec3(1.0, 0.98, 0.95) + max(dot(n, L2), 0.0) * vec3(0.18, 0.34, 0.75));\n"
  "  vec3 r = reflect(-v, n);\n"
  "  vec3 env = mix(vec3(0.03, 0.06, 0.12), vec3(0.45, 0.6, 0.8), clamp(r.y * 0.5 + 0.5, 0.0, 1.0));\n"
  "  float fr = pow(1.0 - max(dot(n, v), 0.0), 4.0);\n"
  "  float sp = pow(max(dot(n, normalize(L1 + v)), 0.0), uGloss) * uSpec;\n"
  "  vec3 c = diff + env * (uEnv + fr * 0.45) + vec3(sp) + uEmit;\n"
  "  c = c / (c + vec3(0.9)) * 1.75;\n"
  "  gl_FragColor = vec4(c, uAlpha);\n"
  "}\n";

static const char *FS_GHOST =
  "@PREC@\n"
  "uniform vec3 uCam; varying vec3 vN; varying vec3 vW;\n"
  "void main(){\n"
  "  float f = 1.0 - abs(dot(normalize(vN), normalize((uCam - vW) * 0.01)));\n"
  "  float a = pow(f, 2.4) * 0.34 + 0.012;\n"
  "  gl_FragColor = vec4(vec3(0.31, 0.66, 1.0) * a, 1.0);\n"
  "}\n";

static const char *FS_FLAT =
  "precision mediump float; uniform vec4 uColor; varying vec3 vN; varying vec3 vW;\n"
  "void main(){ gl_FragColor = uColor; }\n";

/* decals: uv rides in the normal attribute */
static const char *VS_DECAL =
  "attribute vec3 aPos; attribute vec3 aNor; uniform mat4 uVP, uModel; varying vec2 vUV;\n"
  "void main(){ vUV = aNor.xy; gl_Position = uVP * uModel * vec4(aPos, 1.0); }\n";

static const char *FS_FLAG =
  "precision mediump float; varying vec2 vUV;\n"
  "float star5(vec2 p, float r, float rf){\n"
  "  const vec2 k1 = vec2(0.809016994375, -0.587785252292); vec2 k2 = vec2(-k1.x, k1.y);\n"
  "  p.x = abs(p.x); p -= 2.0 * max(dot(k1, p), 0.0) * k1; p -= 2.0 * max(dot(k2, p), 0.0) * k2;\n"
  "  p.x = abs(p.x); p.y -= r; vec2 ba = rf * vec2(-k1.y, k1.x) - vec2(0.0, 1.0);\n"
  "  float h = clamp(dot(p, ba) / dot(ba, ba), 0.0, r);\n"
  "  return length(p - ba * h) * sign(p.y * ba.x - p.x * ba.y);\n"
  "}\n"
  "void main(){\n"
  "  vec2 p = vec2(vUV.x * 1.5, vUV.y);\n"
  "  vec3 red = vec3(0.86, 0.06, 0.1), white = vec3(0.96);\n"
  "  float aa = 0.006;\n"
  "  float outer = smoothstep(aa, -aa, length(p - vec2(0.55, 0.5)) - 0.3);\n"
  "  float inner = smoothstep(aa, -aa, length(p - vec2(0.63, 0.5)) - 0.24);\n"
  "  vec2 q = p - vec2(1.0, 0.5); q = vec2(q.y, -q.x);\n"
  "  float star = smoothstep(aa, -aa, star5(q, 0.15, 0.382));\n"
  "  float w = clamp(outer * (1.0 - inner) + star, 0.0, 1.0);\n"
  "  gl_FragColor = vec4(mix(red, white, w), 1.0);\n"
  "}\n";

static const char *FS_TEXT3D =
  "precision mediump float; uniform sampler2D uFont; varying vec2 vUV;\n"
  "void main(){ float d = texture2D(uFont, vUV).r; float a = smoothstep(0.42, 0.56, d);\n"
  "  if (a < 0.01) discard; gl_FragColor = vec4(0.22, 0.24, 0.28, a); }\n";

static const char *VS_SKY =
  "attribute vec3 aPos; uniform vec3 uF, uR, uU; uniform float uS; varying vec3 vD;\n"
  "void main(){ vD = uF + (aPos.x - uS) * uR + aPos.y * uU; gl_Position = vec4(aPos.xy, 0.9999, 1.0); }\n";
static const char *FS_SKY =
  "@PREC@ varying vec3 vD;\n"
  "void main(){\n"
  "  float e = normalize(vD).y;\n"
  "  vec3 hor = vec3(0.05, 0.155, 0.285), zen = vec3(0.006, 0.018, 0.04), low = vec3(0.025, 0.08, 0.17);\n"
  "  vec3 c = e > 0.0 ? mix(hor, zen, pow(clamp(e / 0.6, 0.0, 1.0), 0.55)) : mix(hor, low, clamp(-e / 0.2, 0.0, 1.0));\n"
  "  float n = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);\n"
  "  gl_FragColor = vec4(c + (n - 0.5) / 255.0, 1.0);\n"
  "}\n";

static const char *VS_TERRAIN =
  "attribute vec3 aPos;\n"
  "uniform mat4 uVP; uniform float uOffset, uBase, uAmp;\n"
  "varying vec3 vW; varying vec2 vQ; varying float vH;\n"
  "float hash(vec2 p){ p = fract(p * vec2(0.1031, 0.1030)); p += dot(p, p.yx + 33.33); return fract((p.x + p.y) * p.x); }\n"
  "float vnoise(vec2 p, float per){\n"
  "  vec2 i = floor(p); vec2 f = fract(p); vec2 u = f * f * (3.0 - 2.0 * f);\n"
  "  vec2 i0 = mod(i, per), i1 = mod(i + 1.0, per);\n"
  "  float a = hash(i0), b = hash(vec2(i1.x, i0.y)), c = hash(vec2(i0.x, i1.y)), d = hash(i1);\n"
  "  return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);\n"
  "}\n"
  "float terrain(vec2 q){\n"
  "  float h = 0.0, amp = 1.0, f = 1.0 / 200.0, per = 64.0, norm = 0.0;\n"
  "  for (int k = 0; k < 5; k++) { h += amp * vnoise(q * f, per); norm += amp; amp *= 0.5; f *= 2.0; per *= 2.0; }\n"
  "  return h / norm;\n"
  "}\n"
  "void main(){\n"
  "  vQ = aPos.xz + vec2(uOffset, 0.0);\n"
  "  float h = terrain(vQ); vH = h;\n"
  "  vec3 w = vec3(aPos.x, uBase + (h - 0.35) * uAmp, aPos.z); vW = w;\n"
  "  gl_Position = uVP * vec4(w, 1.0);\n"
  "}\n";
static const char *FS_TERRAIN =
  "#extension GL_OES_standard_derivatives : enable\n"
  "@PREC@\n"
  "uniform vec3 uCam; uniform float uFogNear, uFogFar;\n"
  "varying vec3 vW; varying vec2 vQ; varying float vH;\n"
  "void main(){\n"
  "  vec3 n = normalize(cross(dFdx(vW), dFdy(vW))); if (n.y < 0.0) n = -n;\n"
  "  float diff = clamp(dot(n, normalize(vec3(0.45, 0.8, 0.3))), 0.0, 1.0);\n"
  "  vec3 base = mix(vec3(0.012, 0.035, 0.08), vec3(0.05, 0.13, 0.25), diff) + vH * vec3(0.02, 0.05, 0.1);\n"
  "  vec2 q = vQ / 16.0; vec2 g = abs(fract(q - 0.5) - 0.5) / fwidth(q);\n"
  "  float line = 1.0 - min(min(g.x, g.y), 1.0);\n"
  "  float dist = distance(vW * 0.01, uCam * 0.01) * 100.0;\n"
  "  line *= mix(0.8, 0.12, smoothstep(0.0, 1100.0, dist));\n"
  "  vec3 col = base + vec3(0.08, 0.45, 0.85) * line * 0.5;\n"
  "  gl_FragColor = vec4(col, 1.0 - smoothstep(uFogNear, uFogFar, dist));\n"
  "}\n";

/* ---------------- state ---------------- */
static GLuint p_lit, p_ghost, p_flat, p_flag, p_text3d, p_sky, p_terrain;
static GLuint sky_vbo, ter_vbo, ter_ibo, font_tex;
static int ter_count;

GLuint scene_font_texture(void) { return font_tex; }

void scene_init(void) {
  p_lit = gl_program(VS_MODEL, FS_LIT);
  p_ghost = gl_program(VS_MODEL, FS_GHOST);
  p_flat = gl_program(VS_MODEL, FS_FLAT);
  p_flag = gl_program(VS_DECAL, FS_FLAG);
  p_text3d = gl_program(VS_DECAL, FS_TEXT3D);
  p_sky = gl_program(VS_SKY, FS_SKY);
  p_terrain = gl_program(VS_TERRAIN, FS_TERRAIN);

  const float sky[] = { -1, -1, 0, 1, -1, 0, 1, 1, 0, -1, -1, 0, 1, 1, 0, -1, 1, 0 };
  glGenBuffers(1, &sky_vbo);
  glBindBuffer(GL_ARRAY_BUFFER, sky_vbo);
  glBufferData(GL_ARRAY_BUFFER, sizeof sky, sky, GL_STATIC_DRAW);

  /* terrain grid: 250 x 250 vertices (fits 16-bit indices) out to ±4000 units,
   * cells ~8 units near the aircraft growing to ~80 at the horizon */
  const int N = 250; const float S = 8000;
  float *v = malloc(sizeof(float) * 3 * N * N);
  for (int j = 0; j < N; j++)
    for (int i = 0; i < N; i++) {
      float *p = v + 3 * (j * N + i);
      float u = -1 + 2.f * i / (N - 1), w = -1 + 2.f * j / (N - 1);
      p[0] = S / 2 * (0.25f * u + 0.75f * u * u * u); p[1] = 0; p[2] = S / 2 * (0.25f * w + 0.75f * w * w * w);
    }
  unsigned short *idx = malloc(sizeof(unsigned short) * 6 * (N - 1) * (N - 1));
  ter_count = 0;
  for (int j = 0; j < N - 1; j++)
    for (int i = 0; i < N - 1; i++) {
      unsigned short a = j * N + i, b = a + 1, c = a + N, d = c + 1;
      idx[ter_count++] = a; idx[ter_count++] = c; idx[ter_count++] = b;
      idx[ter_count++] = b; idx[ter_count++] = c; idx[ter_count++] = d;
    }
  glGenBuffers(1, &ter_vbo); glGenBuffers(1, &ter_ibo);
  glBindBuffer(GL_ARRAY_BUFFER, ter_vbo);
  glBufferData(GL_ARRAY_BUFFER, sizeof(float) * 3 * N * N, v, GL_STATIC_DRAW);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ter_ibo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(unsigned short) * ter_count, idx, GL_STATIC_DRAW);
  free(v); free(idx);

  glGenTextures(1, &font_tex);
  glBindTexture(GL_TEXTURE_2D, font_tex);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, FONT_AW, FONT_AH, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, font_atlas);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void scene_draw_sky(const Camera3D *cam, V3 fwd, V3 right, V3 up, float fovy, float aspect, float shift_ndc) {
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_BLEND);
  glUseProgram(p_sky);
  float ty = tanf(fovy / 2), tx = ty * aspect;
  (void)cam;
  glUniform3f(U(p_sky, "uF"), fwd.x, fwd.y, fwd.z);
  glUniform3f(U(p_sky, "uR"), right.x * tx, right.y * tx, right.z * tx);
  glUniform3f(U(p_sky, "uU"), up.x * ty, up.y * ty, up.z * ty);
  glUniform1f(U(p_sky, "uS"), shift_ndc);
  glBindBuffer(GL_ARRAY_BUFFER, sky_vbo);
  glEnableVertexAttribArray(0);
  glDisableVertexAttribArray(1);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, 0);
  glDrawArrays(GL_TRIANGLES, 0, 6);
  glEnable(GL_DEPTH_TEST);
}

void scene_draw_terrain(const Camera3D *cam, float offset) {
  glUseProgram(p_terrain);
  glUniformMatrix4fv(U(p_terrain, "uVP"), 1, GL_FALSE, cam->vp.m);
  glUniform1f(U(p_terrain, "uOffset"), offset);
  glUniform1f(U(p_terrain, "uBase"), -62);
  glUniform1f(U(p_terrain, "uAmp"), 74);
  glUniform1f(U(p_terrain, "uFogNear"), 700);
  glUniform1f(U(p_terrain, "uFogFar"), 3600);
  glUniform3f(U(p_terrain, "uCam"), cam->eye.x, cam->eye.y, cam->eye.z);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_TRUE);
  glBindBuffer(GL_ARRAY_BUFFER, ter_vbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ter_ibo);
  glEnableVertexAttribArray(0);
  glDisableVertexAttribArray(1);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, 0);
  glDrawElements(GL_TRIANGLES, ter_count, GL_UNSIGNED_SHORT, 0);
  glDisable(GL_BLEND);
}

/* ---------------- aircraft ---------------- */
typedef struct { float r, g, b, spec, gloss, env; } MatDef;
static const MatDef MATS[MAT_COUNT] = {
  [MAT_SKIN] = { 0.70f, 0.73f, 0.77f, 0.30f, 40, 0.10f },
  [MAT_SKIN_DARK] = { 0.50f, 0.53f, 0.57f, 0.30f, 40, 0.10f },
  [MAT_DARK] = { 0.05f, 0.06f, 0.08f, 0.45f, 30, 0.12f },
  [MAT_GLASS] = { 0.04f, 0.06f, 0.10f, 1.00f, 140, 0.28f },
  [MAT_PROP] = { 0.15f, 0.17f, 0.20f, 0.20f, 20, 0.05f },
};
static const GroupId COMP_GRP[COMP_COUNT] = { GRP_WEAPONS, GRP_ENGINE, GRP_RADAR, GRP_FUEL };

static M4 part_matrix(const Part *p, M4 base, float prop_angle) {
  if (!p->spin) return base;
  return m4mul(base, m4mul(m4translate(p->pivot), m4mul(m4rotx(prop_angle), m4translate(v3scale(p->pivot, -1)))));
}
static void bind_part(const Part *p) {
  glBindBuffer(GL_ARRAY_BUFFER, p->vbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, p->ibo);
  glEnableVertexAttribArray(0);
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 24, 0);
  glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 24, (void *)12);
}
static void set_xf(GLuint prog, const Camera3D *cam, M4 model) {
  float n9[9];
  m4normal3(model, n9);
  glUniformMatrix4fv(U(prog, "uVP"), 1, GL_FALSE, cam->vp.m);
  glUniformMatrix4fv(U(prog, "uModel"), 1, GL_FALSE, model.m);
  GLint nl = U(prog, "uNorm");
  if (nl >= 0) glUniformMatrix3fv(nl, 1, GL_FALSE, n9);
  GLint cl = U(prog, "uCam");
  if (cl >= 0) glUniform3f(cl, cam->eye.x, cam->eye.y, cam->eye.z);
}

void scene_draw_model(const Camera3D *cam, const Model *m, M4 root, int xray, float time, float prop_angle) {
  M4 base = m4mul(root, model_norm_matrix(m));
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_TRUE);
  glDisable(GL_CULL_FACE);
  /* pass 1: opaque */
  for (int i = 0; i < m->nparts; i++) {
    const Part *p = &m->parts[i];
    M4 model = part_matrix(p, base, prop_angle);
    if (p->grp >= GRP_WEAPONS) continue;
    if (xray >= 0 && (p->grp == GRP_BODY || p->grp == GRP_DECAL || p->grp == GRP_PROP)) continue;
    if (p->mat == MAT_FLAG || p->mat == MAT_TEXT) {
      GLuint pr = p->mat == MAT_FLAG ? p_flag : p_text3d;
      glUseProgram(pr);
      set_xf(pr, cam, model);
      if (p->mat == MAT_TEXT) {
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, font_tex);
        glUniform1i(U(pr, "uFont"), 0);
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
      }
      glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-1, -2);
      bind_part(p);
      glDrawElements(GL_TRIANGLES, p->count, GL_UNSIGNED_SHORT, 0);
      glDisable(GL_POLYGON_OFFSET_FILL); glDisable(GL_BLEND);
      continue;
    }
    if (p->mat == MAT_GLOW || p->mat == MAT_PROP) continue; /* blended, below */
    const MatDef *d = &MATS[p->mat];
    glUseProgram(p_lit);
    set_xf(p_lit, cam, model);
    glUniform3f(U(p_lit, "uColor"), d->r, d->g, d->b);
    glUniform3f(U(p_lit, "uEmit"), 0, 0, 0);
    glUniform1f(U(p_lit, "uAlpha"), 1);
    glUniform1f(U(p_lit, "uSpec"), d->spec);
    glUniform1f(U(p_lit, "uGloss"), d->gloss);
    glUniform1f(U(p_lit, "uEnv"), d->env);
    bind_part(p);
    glDrawElements(GL_TRIANGLES, p->count, GL_UNSIGNED_SHORT, 0);
  }
  /* pass 2: components (x-ray only), the selected one hot */
  if (xray >= 0) {
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    for (int pass = 0; pass < 2; pass++)
      for (int i = 0; i < m->nparts; i++) {
        const Part *p = &m->parts[i];
        if (p->grp < GRP_WEAPONS) continue;
        int hot = p->grp == COMP_GRP[xray];
        if (hot != pass) continue; /* dim first, hot on top */
        glUseProgram(p_lit);
        set_xf(p_lit, cam, base);
        if (hot) {
          float k = 0.45f + sinf(time * 4) * 0.25f;
          glUniform3f(U(p_lit, "uColor"), 0.88f, 0.48f, 0.12f);
          glUniform3f(U(p_lit, "uEmit"), 1.0f * k, 0.35f * k, 0);
          glUniform1f(U(p_lit, "uAlpha"), 1);
        } else {
          glUniform3f(U(p_lit, "uColor"), 0.23f, 0.43f, 0.6f);
          glUniform3f(U(p_lit, "uEmit"), 0.05f, 0.16f, 0.26f);
          glUniform1f(U(p_lit, "uAlpha"), 0.55f);
        }
        glUniform1f(U(p_lit, "uSpec"), 0.2f); glUniform1f(U(p_lit, "uGloss"), 30); glUniform1f(U(p_lit, "uEnv"), 0.05f);
        bind_part(p);
        glDrawElements(GL_TRIANGLES, p->count, GL_UNSIGNED_SHORT, 0);
      }
    glDisable(GL_BLEND);
  }
  /* pass 3: props + nozzle glow (blended) */
  if (xray < 0) {
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    for (int i = 0; i < m->nparts; i++) {
      const Part *p = &m->parts[i];
      if (p->mat != MAT_GLOW && p->mat != MAT_PROP) continue;
      M4 model = part_matrix(p, base, prop_angle);
      if (p->mat == MAT_GLOW) {
        glUseProgram(p_flat); set_xf(p_flat, cam, model);
        glUniform4f(U(p_flat, "uColor"), 1.0f, 0.48f, 0.16f, 0.35f);
      } else {
        const MatDef *d = &MATS[MAT_PROP];
        glUseProgram(p_lit); set_xf(p_lit, cam, model);
        glUniform3f(U(p_lit, "uColor"), d->r, d->g, d->b); glUniform3f(U(p_lit, "uEmit"), 0, 0, 0);
        glUniform1f(U(p_lit, "uAlpha"), 0.6f); glUniform1f(U(p_lit, "uSpec"), d->spec);
        glUniform1f(U(p_lit, "uGloss"), d->gloss); glUniform1f(U(p_lit, "uEnv"), d->env);
      }
      bind_part(p);
      glDrawElements(GL_TRIANGLES, p->count, GL_UNSIGNED_SHORT, 0);
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
  }
}

void scene_draw_ghosts(const Camera3D *cam, const Model *m, M4 root) {
  M4 base = m4mul(root, model_norm_matrix(m));
  glEnable(GL_BLEND);
  glBlendFunc(GL_ONE, GL_ONE);
  glDepthMask(GL_FALSE);
  glUseProgram(p_ghost);
  set_xf(p_ghost, cam, base);
  for (int i = 0; i < m->nparts; i++) {
    const Part *p = &m->parts[i];
    if (p->grp != GRP_BODY) continue;
    bind_part(p);
    glDrawElements(GL_TRIANGLES, p->count, GL_UNSIGNED_SHORT, 0);
  }
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
}

/* ---------------- icons ---------------- */
void scene_make_icon(Model *m) {
  enum { S = 256 };
  GLuint tex, rb, fbo;
  glGenTextures(1, &tex);
  glBindTexture(GL_TEXTURE_2D, tex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, S, S, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
  glGenRenderbuffers(1, &rb);
  glBindRenderbuffer(GL_RENDERBUFFER, rb);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, S, S);
  glGenFramebuffers(1, &fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rb);
  glViewport(0, 0, S, S);
  glClearColor(0, 0, 0, 1);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

  V3 c = v3scale(v3add(m->bmin, m->bmax), 0.5f);
  float s = fmaxf(m->bmax.x - m->bmin.x, m->bmax.z - m->bmin.z) / 2 * 1.04f;
  Camera3D cam;
  cam.eye = v3(c.x, 100, c.z);
  cam.view = m4lookat(cam.eye, v3(c.x, 0, c.z), v3(1, 0, 0));
  cam.proj = m4ortho(-s, s, -s, s, 0.1f, 200);
  cam.vp = m4mul(cam.proj, cam.view);
  M4 base = model_norm_matrix(m);
  glEnable(GL_DEPTH_TEST);
  glDisable(GL_BLEND);
  glUseProgram(p_flat);
  for (int i = 0; i < m->nparts; i++) {
    const Part *p = &m->parts[i];
    if (p->grp >= GRP_WEAPONS || p->grp == GRP_DECAL) continue;
    set_xf(p_flat, &cam, base);
    glUniform4f(U(p_flat, "uColor"), 1, 1, 1, 1);
    bind_part(p);
    glDrawElements(GL_TRIANGLES, p->count, GL_UNSIGNED_SHORT, 0);
  }
  unsigned char *px = malloc(S * S * 4), *out = calloc(S * S * 4, 1);
  glReadPixels(0, 0, S, S, GL_RGBA, GL_UNSIGNED_BYTE, px);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  /* image row 0 = top (GL rows are bottom-up) */
#define A(x, y) (((x) < 0 || (y) < 0 || (x) >= S || (y) >= S) ? 0 : px[((S - 1 - (y)) * S + (x)) * 4])
  for (int y = 0; y < S; y++)
    for (int x = 0; x < S; x++) {
      if (A(x, y) < 128) continue;
      int edge = A(x - 1, y) < 128 || A(x + 1, y) < 128 || A(x, y - 1) < 128 || A(x, y + 1) < 128 ||
                 A(x - 2, y) < 128 || A(x + 2, y) < 128 || A(x, y - 2) < 128 || A(x, y + 2) < 128;
      unsigned char *o = out + (y * S + x) * 4;
      if (edge) { o[0] = 175; o[1] = 228; o[2] = 255; o[3] = 255; }
      else { o[0] = 25; o[1] = 150; o[2] = 230; o[3] = 95; }
    }
#undef A
  glBindTexture(GL_TEXTURE_2D, tex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, S, S, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  free(px); free(out);
  glDeleteFramebuffers(1, &fbo);
  glDeleteRenderbuffers(1, &rb);
  m->icon = tex;
}
