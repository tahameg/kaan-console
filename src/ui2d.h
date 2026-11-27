/* Immediate-mode 2D drawing in surface pixels (origin top-left): AA lines, fills, SDF text, images. */
#pragma once
#include <GLES2/gl2.h>

typedef struct { float r, g, b, a; } Col;
static inline Col rgba(unsigned hex, float a) {
  Col c = { ((hex >> 16) & 255) / 255.f, ((hex >> 8) & 255) / 255.f, (hex & 255) / 255.f, a };
  return c;
}
static inline Col col_alpha(Col c, float a) { c.a *= a; return c; }

enum { ALIGN_LEFT, ALIGN_CENTER, ALIGN_RIGHT };

void ui_init(GLuint font_texture);
void ui_begin(int width, int height);
void ui_flush(void);

void ui_tri(float x0, float y0, float x1, float y1, float x2, float y2, Col c);
void ui_rect(float x, float y, float w, float h, Col c);
void ui_rect_stroke(float x, float y, float w, float h, float width, Col c);
void ui_line(float x0, float y0, float x1, float y1, float width, Col c);
void ui_polyline(const float *xy, int n, float width, Col c, int closed);
void ui_dashed(const float *xy, int n, float width, float dash, float gap, Col c, int closed);
void ui_fill_convex(const float *xy, int n, Col c);
/* fill between a polyline and a horizontal baseline (x-monotone shapes) */
void ui_fill_to_y(const float *xy, int n, float base_y, Col c);
/* fill between a polyline and a vertical baseline (y-monotone shapes) */
void ui_fill_to_x(const float *xy, int n, float base_x, Col c);
void ui_circle(float cx, float cy, float r, float width, Col c);

/* text: y is the baseline; tracking in px between letters; returns the advance width */
float ui_text(float x, float y, float size, Col c, int align, const char *s);
float ui_text_ex(float x, float y, float size, float tracking, Col c, int align, const char *s);
float ui_text_width(float size, float tracking, const char *s);

void ui_image(GLuint tex, float x, float y, float w, float h, Col tint);
void ui_scissor(int x, int y, int w, int h);   /* surface pixels, top-left origin */
void ui_scissor_off(void);
