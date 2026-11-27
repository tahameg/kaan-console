/* CPU-side mesh building: positions + normals, 16-bit indices (ES 2.0 core). */
#pragma once
#include "mathx.h"

typedef struct {
  float *v;            /* 6 floats per vertex: position, normal (decals put uv in the normal slot) */
  int nv, cv;
  unsigned short *idx;
  int ni, ci;
} MeshData;

void md_free(MeshData *m);
int  md_vertex(MeshData *m, V3 p, V3 n);
void md_tri(MeshData *m, int a, int b, int c);

/* Lofted body through cross-sections; superellipse sections (expo > 2 = boxier). */
typedef struct { float x, w, top, bot, y; } LoftStation;
void geom_loft(MeshData *m, const LoftStation *st, int n, int rings, int seg, float expo, M4 xf);

/* Convex polygon extruded along an axis. plane 'y': points are (x, z), thickness along y.
 * plane 'z': points are (x, y), thickness along z. */
void geom_prism(MeshData *m, const float (*pts)[2], int n, float thickness, char plane, M4 xf);

/* Surface of revolution around +y: profile (radius, y) pairs from bottom to top. */
void geom_lathe(MeshData *m, const float (*prof)[2], int n, int seg, int cap_bottom, int cap_top, M4 xf);
void geom_cylinder(MeshData *m, float r_bottom, float r_top, float h, int seg, int caps, M4 xf);
void geom_capsule(MeshData *m, float r, float len, int seg, M4 xf);
void geom_ellipsoid(MeshData *m, V3 c, V3 radii, int seg, int rings, M4 xf);
void geom_box(MeshData *m, V3 size, M4 xf);
/* quad in the local XY plane (normal +z), uv stored in the normal slot */
void geom_uv_quad(MeshData *m, float w, float h, M4 xf, float u0, float v0, float u1, float v1);

/* rotate a +y axis primitive so its axis lies along +x */
M4 xf_alongx(void);
