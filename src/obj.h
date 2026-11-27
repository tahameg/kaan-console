/* Minimal Wavefront OBJ reader: v, vn, f (any polygon, fan-triangulated; v, v/t, v//n, v/t/n;
 * negative indices), with o / g / usemtl names passed along so callers can map parts. */
#pragma once
#include "mathx.h"

/* called once per triangle; has_n = 0 when the face had no normals */
typedef void (*ObjTriFn)(void *ctx, const char *name, const V3 p[3], const V3 n[3], int has_n);

int obj_read(const char *path, ObjTriFn fn, void *ctx);   /* 0 = ok */
