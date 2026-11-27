/* bakefont — TTF → signed-distance-field glyph atlas as a C header. No dependencies (libc + libm).
 *
 * A minimal TrueType reader: table directory, head/hhea/hmtx/maxp, cmap format 4, loca/glyf with
 * simple and composite glyphs. Outlines (quadratic curves) are flattened to line segments; each
 * atlas pixel stores the signed distance to the outline (inside > 128), nonzero winding rule.
 *
 *   make font    (or: cc -O2 tools/bakefont.c -lm -o bakefont && ./bakefont font.ttf > src/font_data.h) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define PX 44
#define SPREAD 6
#define AW 640
#define AH 384

static const unsigned extra[] = { 0xC7, 0xD6, 0xDC, 0xE7, 0xF6, 0xFC, 0x11E, 0x11F, 0x130, 0x131, 0x15E, 0x15F,
                                  0xB0, 0x3B1, 0xB7, 0x2022, 0x2013, 0x2014, 0xBB };

/* ---------------- big-endian readers ---------------- */
static unsigned char *F; static long FLEN;
static unsigned u8(long o) { return o >= 0 && o < FLEN ? F[o] : 0; }
static unsigned u16(long o) { return (u8(o) << 8) | u8(o + 1); }
static int s16(long o) { return (short)u16(o); }
static unsigned u32(long o) { return (u16(o) << 16) | u16(o + 2); }

static long table(const char *tag) {
  unsigned n = u16(4);
  for (unsigned i = 0; i < n; i++) {
    long r = 12 + 16 * i;
    if (r + 16 <= FLEN && !memcmp(F + r, tag, 4)) return (long)u32(r + 8);
  }
  return 0;
}

static long t_head, t_hhea, t_hmtx, t_loca, t_glyf, t_cmap, t_maxp;
static int units_per_em, loca_long, num_hmetrics, num_glyphs;

static int glyph_index(unsigned cp) {
  unsigned n = u16(t_cmap + 2);
  long sub = 0;
  for (unsigned i = 0; i < n; i++) {
    long r = t_cmap + 4 + 8 * i;
    unsigned pid = u16(r), eid = u16(r + 2);
    long off = t_cmap + u32(r + 4);
    if (u16(off) == 4 && ((pid == 3 && eid == 1) || pid == 0)) { sub = off; break; }
  }
  if (!sub || cp > 0xFFFF) return 0;
  unsigned segx2 = u16(sub + 6);
  long ends = sub + 14, starts = ends + segx2 + 2, deltas = starts + segx2, ranges = deltas + segx2;
  for (unsigned i = 0; i < segx2 / 2; i++) {
    unsigned end = u16(ends + 2 * i), start = u16(starts + 2 * i);
    if (cp > end) continue;
    if (cp < start) return 0;
    unsigned ro = u16(ranges + 2 * i);
    if (!ro) return (cp + u16(deltas + 2 * i)) & 0xFFFF;
    unsigned g = u16(ranges + 2 * i + ro + 2 * (cp - start));
    return g ? (g + u16(deltas + 2 * i)) & 0xFFFF : 0;
  }
  return 0;
}

static long glyph_offset(int g, long *len) {
  long a, b;
  if (g >= num_glyphs) { *len = 0; return 0; }
  if (loca_long) { a = u32(t_loca + 4 * g); b = u32(t_loca + 4 * g + 4); }
  else { a = 2L * u16(t_loca + 2 * g); b = 2L * u16(t_loca + 2 * g + 2); }
  *len = b - a;
  return t_glyf + a;
}

static int advance(int g) { return u16(t_hmtx + 4 * (g < num_hmetrics ? g : num_hmetrics - 1)); }

/* ---------------- outlines → segments ---------------- */
typedef struct { float x0, y0, x1, y1; } Seg;
static Seg *segs; static int nseg, cseg;
static void add_seg(float x0, float y0, float x1, float y1) {
  if (x0 == x1 && y0 == y1) return;
  if (nseg == cseg) { cseg = cseg ? cseg * 2 : 256; segs = realloc(segs, sizeof(Seg) * cseg); }
  segs[nseg++] = (Seg){ x0, y0, x1, y1 };
}
static void add_quad(float x0, float y0, float cx, float cy, float x1, float y1) {
  float px = x0, py = y0;
  for (int i = 1; i <= 8; i++) {
    float t = i / 8.f, u = 1 - t;
    float x = u * u * x0 + 2 * u * t * cx + t * t * x1, y = u * u * y0 + 2 * u * t * cy + t * t * y1;
    add_seg(px, py, x, y); px = x; py = y;
  }
}

/* m = 2x2 transform + offset (composite glyphs place their parts with it) */
static void load_glyph(int g, const float m[6], int depth) {
  long len, o = glyph_offset(g, &len);
  if (len <= 0 || depth > 8) return;
  int nc = s16(o);
  if (nc >= 0) {
    long p = o + 10;
    int npts = nc ? (int)u16(p + 2 * (nc - 1)) + 1 : 0;
    unsigned short *ends = malloc(sizeof(short) * (nc + 1));
    for (int i = 0; i < nc; i++) ends[i] = u16(p + 2 * i);
    p += 2 * nc;
    p += 2 + u16(p); /* skip hinting instructions */
    unsigned char *fl = malloc(npts + 1);
    for (int i = 0; i < npts;) {
      unsigned f = u8(p++); fl[i++] = f;
      if (f & 8) { unsigned r = u8(p++); while (r-- && i < npts) fl[i++] = f; }
    }
    float *X = malloc(sizeof(float) * (npts + 1)), *Y = malloc(sizeof(float) * (npts + 1));
    int v = 0;
    for (int i = 0; i < npts; i++) {
      if (fl[i] & 2) { int d = u8(p++); v += (fl[i] & 16) ? d : -d; }
      else if (!(fl[i] & 16)) { v += s16(p); p += 2; }
      X[i] = v;
    }
    v = 0;
    for (int i = 0; i < npts; i++) {
      if (fl[i] & 4) { int d = u8(p++); v += (fl[i] & 32) ? d : -d; }
      else if (!(fl[i] & 32)) { v += s16(p); p += 2; }
      Y[i] = v;
    }
    for (int i = 0; i < npts; i++) {
      float x = X[i], y = Y[i];
      X[i] = m[0] * x + m[2] * y + m[4]; Y[i] = m[1] * x + m[3] * y + m[5];
    }
    int s = 0;
    for (int c = 0; c < nc; c++) {
      int e = ends[c], n = e - s + 1;
      if (n < 2) { s = e + 1; continue; }
      /* start on an on-curve point (or the midpoint of two off-curve points) */
      int first = -1;
      for (int k = 0; k < n; k++) if (fl[s + k] & 1) { first = k; break; }
      float sx, sy;
      if (first < 0) { sx = (X[s] + X[s + 1]) / 2; sy = (Y[s] + Y[s + 1]) / 2; first = 0; }
      else { sx = X[s + first]; sy = Y[s + first]; }
      float px = sx, py = sy, cx = 0, cy = 0; int have_c = 0;
      for (int k = 1; k <= n; k++) {
        int i = s + (first + k) % n;
        float x = X[i], y = Y[i];
        if (fl[i] & 1) {
          if (have_c) add_quad(px, py, cx, cy, x, y); else add_seg(px, py, x, y);
          px = x; py = y; have_c = 0;
        } else {
          if (have_c) { float mx = (cx + x) / 2, my = (cy + y) / 2; add_quad(px, py, cx, cy, mx, my); px = mx; py = my; }
          cx = x; cy = y; have_c = 1;
        }
      }
      if (have_c) add_quad(px, py, cx, cy, sx, sy); else add_seg(px, py, sx, sy);
      s = e + 1;
    }
    free(ends); free(fl); free(X); free(Y);
    return;
  }
  long p = o + 10;
  unsigned flags;
  do {
    flags = u16(p); int gi = u16(p + 2); p += 4;
    float dx, dy;
    if (flags & 1) { dx = s16(p); dy = s16(p + 2); p += 4; }
    else { dx = (signed char)u8(p); dy = (signed char)u8(p + 1); p += 2; }
    float a = 1, b = 0, c = 0, d = 1;
    if (flags & 8) { a = d = s16(p) / 16384.f; p += 2; }
    else if (flags & 0x40) { a = s16(p) / 16384.f; d = s16(p + 2) / 16384.f; p += 4; }
    else if (flags & 0x80) { a = s16(p) / 16384.f; b = s16(p + 2) / 16384.f; c = s16(p + 4) / 16384.f; d = s16(p + 6) / 16384.f; p += 8; }
    float cm[6] = { m[0] * a + m[2] * b, m[1] * a + m[3] * b, m[0] * c + m[2] * d, m[1] * c + m[3] * d,
                    m[0] * dx + m[2] * dy + m[4], m[1] * dx + m[3] * dy + m[5] };
    load_glyph(gi, cm, depth + 1);
  } while (flags & 0x20);
}

/* ---------------- signed distance ---------------- */
static float seg_dist(const Seg *s, float x, float y) {
  float dx = s->x1 - s->x0, dy = s->y1 - s->y0;
  float t = ((x - s->x0) * dx + (y - s->y0) * dy) / (dx * dx + dy * dy);
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  float ex = s->x0 + t * dx - x, ey = s->y0 + t * dy - y;
  return sqrtf(ex * ex + ey * ey);
}
static int winding(float x, float y) {
  int w = 0;
  for (int i = 0; i < nseg; i++) {
    const Seg *s = &segs[i];
    if ((s->y0 <= y) != (s->y1 <= y)) {
      float xi = s->x0 + (y - s->y0) * (s->x1 - s->x0) / (s->y1 - s->y0);
      if (xi > x) w += s->y1 > s->y0 ? 1 : -1;
    }
  }
  return w;
}

int main(int argc, char **argv) {
  if (argc < 2) { fprintf(stderr, "usage: bakefont font.ttf > font_data.h\n"); return 1; }
  FILE *f = fopen(argv[1], "rb");
  if (!f) { perror(argv[1]); return 1; }
  fseek(f, 0, SEEK_END); FLEN = ftell(f); fseek(f, 0, SEEK_SET);
  F = malloc(FLEN);
  if (fread(F, 1, FLEN, f) != (size_t)FLEN) { fprintf(stderr, "read failed\n"); return 1; }
  fclose(f);
  t_head = table("head"); t_hhea = table("hhea"); t_hmtx = table("hmtx"); t_loca = table("loca");
  t_glyf = table("glyf"); t_cmap = table("cmap"); t_maxp = table("maxp");
  if (!t_head || !t_hhea || !t_hmtx || !t_loca || !t_glyf || !t_cmap || !t_maxp) {
    fprintf(stderr, "not a TrueType (glyf) font\n"); return 1;
  }
  units_per_em = u16(t_head + 18); loca_long = s16(t_head + 50);
  num_hmetrics = u16(t_hhea + 34); num_glyphs = u16(t_maxp + 4);
  float scale = (float)PX / units_per_em;

  unsigned char *atlas = calloc(AW * AH, 1);
  unsigned cps[200]; int n = 0;
  for (unsigned c = 32; c < 127; c++) cps[n++] = c;
  for (size_t i = 0; i < sizeof extra / sizeof *extra; i++) cps[n++] = extra[i];

  const char *base = strrchr(argv[1], '/') ? strrchr(argv[1], '/') + 1 : argv[1];
  printf("/* generated by tools/bakefont.c from %s — SDF atlas, %dpx, spread %d */\n", base, PX, SPREAD);
  printf("#pragma once\n#define FONT_PX %d\n#define FONT_SPREAD %d\n#define FONT_AW %d\n#define FONT_AH %d\n", PX, SPREAD, AW, AH);
  printf("#define FONT_ASCENT %d\n#define FONT_DESCENT %d\n#define FONT_LINE %d\n",
         (int)lroundf(s16(t_hhea + 4) * scale), (int)lroundf(s16(t_hhea + 6) * scale),
         (int)lroundf((s16(t_hhea + 4) - s16(t_hhea + 6) + s16(t_hhea + 8)) * scale));
  printf("typedef struct { unsigned cp; short x, y, w, h, left, top, adv; } FontGlyph;\n");
  printf("static const FontGlyph font_glyphs[] = {\n");
  int x = 1, y = 1, rowh = 0, out = 0;
  for (int i = 0; i < n; i++) {
    int g = glyph_index(cps[i]);
    if (!g && cps[i] != 32) continue;
    nseg = 0;
    const float id[6] = { 1, 0, 0, 1, 0, 0 };
    load_glyph(g, id, 0);
    int w = 0, h = 0, left = 0, top = 0;
    if (nseg) {
      float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
      for (int k = 0; k < nseg; k++) {
        Seg *s = &segs[k];
        s->x0 *= scale; s->y0 *= scale; s->x1 *= scale; s->y1 *= scale; /* pixels, y up */
        x0 = fminf(x0, fminf(s->x0, s->x1)); x1 = fmaxf(x1, fmaxf(s->x0, s->x1));
        y0 = fminf(y0, fminf(s->y0, s->y1)); y1 = fmaxf(y1, fmaxf(s->y0, s->y1));
      }
      left = (int)floorf(x0) - SPREAD; top = (int)ceilf(y1) + SPREAD;
      w = (int)ceilf(x1) + SPREAD - left; h = top - ((int)floorf(y0) - SPREAD);
      if (x + w + 1 >= AW) { x = 1; y += rowh + 1; rowh = 0; }
      if (y + h + 1 >= AH) { fprintf(stderr, "atlas full at U+%04X\n", cps[i]); return 1; }
      for (int r = 0; r < h; r++)
        for (int c = 0; c < w; c++) {
          float px = left + c + 0.5f, py = top - r - 0.5f, d = 1e9f;
          for (int k = 0; k < nseg; k++) d = fminf(d, seg_dist(&segs[k], px, py));
          if (!winding(px, py)) d = -d;
          int v = (int)lroundf(128 + d * (127.f / SPREAD));
          atlas[(y + r) * AW + x + c] = v < 0 ? 0 : v > 255 ? 255 : v;
        }
    }
    printf(" {%u,%d,%d,%d,%d,%d,%d,%d},\n", cps[i], x, y, w, h, left, top, (int)lroundf(advance(g) * scale));
    if (w) { x += w + 1; if (h > rowh) rowh = h; }
    out++;
  }
  printf("};\n#define FONT_GLYPHS %d\nstatic const unsigned char font_atlas[%d] = {\n", out, AW * AH);
  for (int i = 0; i < AW * AH; i++) printf("%d%s", atlas[i], (i % 64 == 63) ? ",\n" : ",");
  printf("};\n");
  fprintf(stderr, "baked %d glyphs, atlas used to row %d of %d\n", out, y + rowh, AH);
  return 0;
}
