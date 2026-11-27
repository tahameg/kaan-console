#include "png.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned crc_table[256];
static void crc_init(void) {
  for (unsigned n = 0; n < 256; n++) { unsigned c = n; for (int k = 0; k < 8; k++) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1; crc_table[n] = c; }
}
static unsigned crc(unsigned c, const unsigned char *b, size_t n) { c ^= 0xffffffffu; while (n--) c = crc_table[(c ^ *b++) & 255] ^ (c >> 8); return c ^ 0xffffffffu; }
static void be32(unsigned char *p, unsigned v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void chunk(FILE *f, const char *type, const unsigned char *data, unsigned len) {
  unsigned char hdr[8]; be32(hdr, len); memcpy(hdr + 4, type, 4);
  fwrite(hdr, 1, 8, f); if (len) fwrite(data, 1, len, f);
  unsigned c = crc(0, (const unsigned char *)type, 4); c = crc(c, data, len);
  unsigned char cb[4]; be32(cb, c); fwrite(cb, 1, 4, f);
}

int png_write_gl(const char *path, int w, int h, const unsigned char *px) {
  crc_init();
  size_t row = (size_t)w * 3 + 1, raw_len = row * h;
  unsigned char *raw = malloc(raw_len);
  for (int y = 0; y < h; y++) {
    unsigned char *r = raw + y * row; r[0] = 0;
    const unsigned char *src = px + (size_t)(h - 1 - y) * w * 4;
    for (int x = 0; x < w; x++) { r[1 + 3 * x] = src[4 * x]; r[2 + 3 * x] = src[4 * x + 1]; r[3 + 3 * x] = src[4 * x + 2]; }
  }
  size_t blocks = (raw_len + 65534) / 65535, zlen = 2 + raw_len + blocks * 5 + 4;
  unsigned char *z = malloc(zlen), *o = z;
  *o++ = 0x78; *o++ = 0x01;
  unsigned a = 1, b = 0;
  for (size_t i = 0; i < raw_len; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
  for (size_t off = 0; off < raw_len; off += 65535) {
    unsigned n = (unsigned)(raw_len - off < 65535 ? raw_len - off : 65535);
    *o++ = off + n >= raw_len; *o++ = n & 255; *o++ = n >> 8; *o++ = ~n & 255; *o++ = (~n >> 8) & 255;
    memcpy(o, raw + off, n); o += n;
  }
  be32(o, (b << 16) | a); o += 4;
  FILE *f = fopen(path, "wb");
  if (!f) { free(raw); free(z); return 1; }
  static const unsigned char sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
  fwrite(sig, 1, 8, f);
  unsigned char ih[13]; be32(ih, w); be32(ih + 4, h); ih[8] = 8; ih[9] = 2; ih[10] = ih[11] = ih[12] = 0;
  chunk(f, "IHDR", ih, 13);
  chunk(f, "IDAT", z, (unsigned)(o - z));
  chunk(f, "IEND", NULL, 0);
  fclose(f); free(raw); free(z);
  return 0;
}
