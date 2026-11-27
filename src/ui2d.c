#include "ui2d.h"
#include "font.h"
#include "scene.h"
#include <math.h>
#include <stdlib.h>

/* vertex: x y | u v | r g b a | mode param */
#define FLOATS 10
#define MAXV 60000
static float buf[MAXV * FLOATS];
static int nv;
static GLuint prog, vbo, font_tex, cur_img;
static int W, H;
static GLint u_screen, u_font, u_img;

static const char *VS =
  "attribute vec2 aXY; attribute vec2 aUV; attribute vec4 aCol; attribute vec2 aMode;\n"
  "uniform vec2 uScreen; varying vec2 vUV; varying vec4 vCol; varying vec2 vMode;\n"
  "void main(){ vUV = aUV; vCol = aCol; vMode = aMode;\n"
  "  gl_Position = vec4(aXY.x / uScreen.x * 2.0 - 1.0, 1.0 - aXY.y / uScreen.y * 2.0, 0.0, 1.0); }\n";
static const char *FS =
  "precision mediump float;\n"
  "uniform sampler2D uFont, uImg; varying vec2 vUV; varying vec4 vCol; varying vec2 vMode;\n"
  "void main(){\n"
  "  vec4 c = vCol;\n"
  "  if (vMode.x > 2.5) c *= texture2D(uImg, vUV);\n"
  "  else if (vMode.x > 1.5) { float d = texture2D(uFont, vUV).r; c.a *= smoothstep(0.5 - vMode.y, 0.5 + vMode.y, d + 0.03); }\n"
  "  else if (vMode.x > 0.5) c.a *= clamp(vMode.y + 0.5 - abs(vUV.x), 0.0, 1.0);\n"
  "  gl_FragColor = c;\n"
  "}\n";

void ui_init(GLuint ft) {
  font_tex = ft;
  prog = gl_program(VS, FS);
  /* gl_program binds aPos/aNor; bind ours and relink */
  glBindAttribLocation(prog, 0, "aXY"); glBindAttribLocation(prog, 1, "aUV");
  glBindAttribLocation(prog, 2, "aCol"); glBindAttribLocation(prog, 3, "aMode");
  glLinkProgram(prog);
  u_screen = glGetUniformLocation(prog, "uScreen");
  u_font = glGetUniformLocation(prog, "uFont");
  u_img = glGetUniformLocation(prog, "uImg");
  glGenBuffers(1, &vbo);
}

void ui_begin(int w, int h) { W = w; H = h; nv = 0; cur_img = 0; }

void ui_flush(void) {
  if (!nv) return;
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glUseProgram(prog);
  glUniform2f(u_screen, (float)W, (float)H);
  glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, font_tex); glUniform1i(u_font, 0);
  glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, cur_img ? cur_img : font_tex); glUniform1i(u_img, 1);
  glActiveTexture(GL_TEXTURE0);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, sizeof(float) * FLOATS * nv, buf, GL_STREAM_DRAW);
  for (int a = 0; a < 4; a++) glEnableVertexAttribArray(a);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, FLOATS * 4, (void *)0);
  glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, FLOATS * 4, (void *)8);
  glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, FLOATS * 4, (void *)16);
  glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, FLOATS * 4, (void *)32);
  glDrawArrays(GL_TRIANGLES, 0, nv);
  for (int a = 2; a < 4; a++) glDisableVertexAttribArray(a);
  nv = 0;
}

static void vtx(float x, float y, float u, float v, Col c, float mode, float param) {
  if (nv >= MAXV) ui_flush();
  float *d = buf + nv * FLOATS;
  d[0] = x; d[1] = y; d[2] = u; d[3] = v; d[4] = c.r; d[5] = c.g; d[6] = c.b; d[7] = c.a; d[8] = mode; d[9] = param;
  nv++;
}
static void ensure(int n) { if (nv + n > MAXV) ui_flush(); }

void ui_tri(float x0, float y0, float x1, float y1, float x2, float y2, Col c) {
  ensure(3);
  vtx(x0, y0, 0, 0, c, 0, 0); vtx(x1, y1, 0, 0, c, 0, 0); vtx(x2, y2, 0, 0, c, 0, 0);
}
void ui_rect(float x, float y, float w, float h, Col c) { ui_tri(x, y, x + w, y, x + w, y + h, c); ui_tri(x, y, x + w, y + h, x, y + h, c); }

/* AA line: a quad 1px wider than the line on each side; uv.x = signed distance across in px */
void ui_line(float x0, float y0, float x1, float y1, float width, Col c) {
  float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
  if (l < 1e-4f) return;
  float hw = width * 0.5f, e = hw + 1.0f;
  float nx = -dy / l * e, ny = dx / l * e;
  ensure(6);
  vtx(x0 + nx, y0 + ny, e, 0, c, 1, hw); vtx(x1 + nx, y1 + ny, e, 0, c, 1, hw); vtx(x1 - nx, y1 - ny, -e, 0, c, 1, hw);
  vtx(x0 + nx, y0 + ny, e, 0, c, 1, hw); vtx(x1 - nx, y1 - ny, -e, 0, c, 1, hw); vtx(x0 - nx, y0 - ny, -e, 0, c, 1, hw);
}
void ui_rect_stroke(float x, float y, float w, float h, float width, Col c) {
  const float p[8] = { x, y, x + w, y, x + w, y + h, x, y + h };
  ui_polyline(p, 4, width, c, 1);
}
void ui_polyline(const float *p, int n, float width, Col c, int closed) {
  for (int i = 0; i + 1 < n; i++) ui_line(p[2 * i], p[2 * i + 1], p[2 * i + 2], p[2 * i + 3], width, c);
  if (closed && n > 2) ui_line(p[2 * n - 2], p[2 * n - 1], p[0], p[1], width, c);
}
void ui_dashed(const float *p, int n, float width, float dash, float gap, Col c, int closed) {
  float phase = 0; int on = 1;
  int segs = closed ? n : n - 1;
  for (int i = 0; i < segs; i++) {
    float ax = p[2 * i], ay = p[2 * i + 1], bx = p[2 * ((i + 1) % n)], by = p[2 * ((i + 1) % n) + 1];
    float l = sqrtf((bx - ax) * (bx - ax) + (by - ay) * (by - ay)), t = 0;
    while (t < l) {
      float run = (on ? dash : gap) - phase, t1 = fminf(l, t + run);
      if (on) ui_line(ax + (bx - ax) * t / l, ay + (by - ay) * t / l, ax + (bx - ax) * t1 / l, ay + (by - ay) * t1 / l, width, c);
      phase += t1 - t;
      if (phase >= (on ? dash : gap) - 1e-4f) { phase = 0; on = !on; }
      t = t1;
    }
  }
}
void ui_fill_convex(const float *p, int n, Col c) {
  for (int i = 1; i + 1 < n; i++) ui_tri(p[0], p[1], p[2 * i], p[2 * i + 1], p[2 * i + 2], p[2 * i + 3], c);
}
void ui_fill_to_y(const float *p, int n, float by, Col c) {
  for (int i = 0; i + 1 < n; i++) {
    float x0 = p[2 * i], y0 = p[2 * i + 1], x1 = p[2 * i + 2], y1 = p[2 * i + 3];
    ui_tri(x0, y0, x1, y1, x1, by, c); ui_tri(x0, y0, x1, by, x0, by, c);
  }
}
void ui_fill_to_x(const float *p, int n, float bx, Col c) {
  for (int i = 0; i + 1 < n; i++) {
    float x0 = p[2 * i], y0 = p[2 * i + 1], x1 = p[2 * i + 2], y1 = p[2 * i + 3];
    ui_tri(x0, y0, x1, y1, bx, y1, c); ui_tri(x0, y0, bx, y1, bx, y0, c);
  }
}
void ui_circle(float cx, float cy, float r, float width, Col c) {
  float p[96];
  for (int i = 0; i < 48; i++) { float a = i * 6.2831853f / 48; p[2 * i] = cx + cosf(a) * r; p[2 * i + 1] = cy + sinf(a) * r; }
  ui_polyline(p, 48, width, c, 1);
}

#define CONDENSE 0.86f
float ui_text_width(float size, float tracking, const char *s) {
  float sc = size / FONT_PX, w = 0; int n = 0;
  for (const char *p = s; *p;) { w += font_glyph(utf8_next(&p))->adv * sc * CONDENSE; n++; }
  return w + (n > 1 ? (n - 1) * tracking : 0);
}
float ui_text_ex(float x, float y, float size, float tracking, Col c, int align, const char *s) {
  float w = ui_text_width(size, tracking, s);
  if (align == ALIGN_CENTER) x -= w / 2; else if (align == ALIGN_RIGHT) x -= w;
  float sc = size / FONT_PX;
  float smooth = fminf(0.25f, 0.075f / sc);
  for (const char *p = s; *p;) {
    const FontGlyph *g = font_glyph(utf8_next(&p));
    if (g->w) {
      float x0 = x + g->left * sc * CONDENSE, y0 = y - g->top * sc;
      float x1 = x0 + g->w * sc * CONDENSE, y1 = y0 + g->h * sc;
      float u0 = (float)g->x / FONT_AW, v0 = (float)g->y / FONT_AH, u1 = (float)(g->x + g->w) / FONT_AW, v1 = (float)(g->y + g->h) / FONT_AH;
      ensure(6);
      vtx(x0, y0, u0, v0, c, 2, smooth); vtx(x1, y0, u1, v0, c, 2, smooth); vtx(x1, y1, u1, v1, c, 2, smooth);
      vtx(x0, y0, u0, v0, c, 2, smooth); vtx(x1, y1, u1, v1, c, 2, smooth); vtx(x0, y1, u0, v1, c, 2, smooth);
    }
    x += g->adv * sc * CONDENSE + tracking;
  }
  return w;
}
float ui_text(float x, float y, float size, Col c, int align, const char *s) { return ui_text_ex(x, y, size, size * 0.03f, c, align, s); }

void ui_image(GLuint tex, float x, float y, float w, float h, Col t) {
  if (cur_img != tex) { ui_flush(); cur_img = tex; }
  ensure(6);
  vtx(x, y, 0, 0, t, 3, 0); vtx(x + w, y, 1, 0, t, 3, 0); vtx(x + w, y + h, 1, 1, t, 3, 0);
  vtx(x, y, 0, 0, t, 3, 0); vtx(x + w, y + h, 1, 1, t, 3, 0); vtx(x, y + h, 0, 1, t, 3, 0);
}

void ui_scissor(int x, int y, int w, int h) { ui_flush(); glEnable(GL_SCISSOR_TEST); glScissor(x, H - (y + h), w, h); }
void ui_scissor_off(void) { ui_flush(); glDisable(GL_SCISSOR_TEST); }
