/* Glyph lookup over the baked SDF atlas (font_data.h) + UTF-8 decoding. */
#pragma once
#include "font_data.h"

static inline const FontGlyph *font_glyph(unsigned cp) {
  for (int i = 0; i < FONT_GLYPHS; i++) if (font_glyphs[i].cp == cp) return &font_glyphs[i];
  for (int i = 0; i < FONT_GLYPHS; i++) if (font_glyphs[i].cp == '?') return &font_glyphs[i];
  return &font_glyphs[0];
}

static inline unsigned utf8_next(const char **s) {
  const unsigned char *p = (const unsigned char *)*s;
  unsigned c = *p;
  if (c < 0x80) { *s += 1; return c; }
  if ((c >> 5) == 6 && p[1]) { *s += 2; return ((c & 31) << 6) | (p[1] & 63); }
  if ((c >> 4) == 14 && p[1] && p[2]) { *s += 3; return ((c & 15) << 12) | ((p[1] & 63) << 6) | (p[2] & 63); }
  if ((c >> 3) == 30 && p[1] && p[2] && p[3]) { *s += 4; return ((c & 7) << 18) | ((p[1] & 63) << 12) | ((p[2] & 63) << 6) | (p[3] & 63); }
  *s += 1; return '?';
}
