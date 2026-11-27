#include "geom.h"
#include <stdlib.h>
#include <stdio.h>

void md_free(MeshData *m) { free(m->v); free(m->idx); memset(m, 0, sizeof *m); }

int md_vertex(MeshData *m, V3 p, V3 n) {
  if (m->nv >= 65535) { fprintf(stderr, "mesh: too many vertices\n"); exit(1); }
  if (m->nv == m->cv) { m->cv = m->cv ? m->cv * 2 : 256; m->v = realloc(m->v, sizeof(float) * 6 * m->cv); }
  float *d = m->v + 6 * m->nv;
  d[0] = p.x; d[1] = p.y; d[2] = p.z; d[3] = n.x; d[4] = n.y; d[5] = n.z;
  return m->nv++;
}

void md_tri(MeshData *m, int a, int b, int c) {
  if (m->ni + 3 > m->ci) { m->ci = m->ci ? m->ci * 2 : 768; m->idx = realloc(m->idx, sizeof(unsigned short) * m->ci); }
  m->idx[m->ni++] = (unsigned short)a; m->idx[m->ni++] = (unsigned short)b; m->idx[m->ni++] = (unsigned short)c;
}

static int vx(MeshData *m, M4 xf, V3 p, V3 n) { return md_vertex(m, m4point(xf, p), v3norm(m4dir(xf, n))); }

/* smooth normals for vertices [v0, nv) from triangles [i0, ni) */
static void smooth_normals(MeshData *m, int v0, int i0) {
  for (int i = v0; i < m->nv; i++) m->v[6 * i + 3] = m->v[6 * i + 4] = m->v[6 * i + 5] = 0;
  for (int t = i0; t < m->ni; t += 3) {
    int a = m->idx[t], b = m->idx[t + 1], c = m->idx[t + 2];
    V3 pa = v3(m->v[6 * a], m->v[6 * a + 1], m->v[6 * a + 2]);
    V3 pb = v3(m->v[6 * b], m->v[6 * b + 1], m->v[6 * b + 2]);
    V3 pc = v3(m->v[6 * c], m->v[6 * c + 1], m->v[6 * c + 2]);
    V3 fn = v3cross(v3sub(pb, pa), v3sub(pc, pa));
    int vs[3] = { a, b, c };
    for (int k = 0; k < 3; k++) { m->v[6 * vs[k] + 3] += fn.x; m->v[6 * vs[k] + 4] += fn.y; m->v[6 * vs[k] + 5] += fn.z; }
  }
  for (int i = v0; i < m->nv; i++) {
    V3 n = v3norm(v3(m->v[6 * i + 3], m->v[6 * i + 4], m->v[6 * i + 5]));
    m->v[6 * i + 3] = n.x; m->v[6 * i + 4] = n.y; m->v[6 * i + 5] = n.z;
  }
}

static float catmull(float p0, float p1, float p2, float p3, float t) {
  return 0.5f * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (-p0 + 3 * p1 - 3 * p2 + p3) * t * t * t);
}
static float spow(float v, float e) { return (v < 0 ? -1.f : 1.f) * powf(fabsf(v), e); }

void geom_loft(MeshData *m, const LoftStation *st, int n, int rings, int seg, float expo, M4 xf) {
  int v0 = m->nv, i0 = m->ni;
  float e = 2.f / expo;
  for (int r = 0; r < rings; r++) {
    float u = (float)r / (rings - 1) * (n - 1);
    int i = (int)u; if (i > n - 2) i = n - 2;
    float f = u - i;
    const LoftStation *a = &st[i > 0 ? i - 1 : 0], *b = &st[i], *c = &st[i + 1], *d = &st[i + 2 < n ? i + 2 : n - 1];
    float x = catmull(a->x, b->x, c->x, d->x, f);
    float w = fmaxf(catmull(a->w, b->w, c->w, d->w, f), 0.001f);
    float top = fmaxf(catmull(a->top, b->top, c->top, d->top, f), 0.001f);
    float bot = fmaxf(catmull(a->bot, b->bot, c->bot, d->bot, f), 0.001f);
    float y = catmull(a->y, b->y, c->y, d->y, f);
    for (int j = 0; j < seg; j++) {
      float th = (float)j / seg * 2 * PI_F, cs = cosf(th), sn = sinf(th);
      V3 p = v3(x, y + (sn >= 0 ? top : bot) * spow(sn, e), w * spow(cs, e));
      md_vertex(m, m4point(xf, p), v3(0, 0, 0));
    }
  }
  for (int r = 0; r < rings - 1; r++)
    for (int j = 0; j < seg; j++) {
      int a = v0 + r * seg + j, b = v0 + r * seg + (j + 1) % seg, c = v0 + (r + 1) * seg + j, d = v0 + (r + 1) * seg + (j + 1) % seg;
      md_tri(m, a, c, b); md_tri(m, b, c, d);
    }
  for (int end = 0; end < 2; end++) {
    int ring = end ? rings - 1 : 0;
    V3 cen = v3(0, 0, 0);
    for (int j = 0; j < seg; j++) { int k = v0 + ring * seg + j; cen = v3add(cen, v3(m->v[6 * k], m->v[6 * k + 1], m->v[6 * k + 2])); }
    int ci = md_vertex(m, v3scale(cen, 1.f / seg), v3(0, 0, 0));
    for (int j = 0; j < seg; j++) {
      int a = v0 + ring * seg + j, b = v0 + ring * seg + (j + 1) % seg;
      if (end) md_tri(m, ci, a, b); else md_tri(m, ci, b, a);
    }
  }
  smooth_normals(m, v0, i0);
}

void geom_prism(MeshData *m, const float (*pts)[2], int n, float t, char plane, M4 xf) {
  /* local frame: polygon in (a, b), extrusion along c */
  V3 P[32][2];
  for (int i = 0; i < n; i++) {
    float a = pts[i][0], b = pts[i][1];
    if (plane == 'y') { P[i][0] = v3(a, t / 2, b); P[i][1] = v3(a, -t / 2, b); }
    else { P[i][0] = v3(a, b, t / 2); P[i][1] = v3(a, b, -t / 2); }
  }
  V3 up = plane == 'y' ? v3(0, 1, 0) : v3(0, 0, 1);
  /* orientation of the polygon relative to `up` */
  float area = 0;
  for (int i = 0; i < n; i++) { int j = (i + 1) % n; area += pts[i][0] * pts[j][1] - pts[j][0] * pts[i][1]; }
  int ccw_up = plane == 'y' ? area < 0 : area > 0; /* (x,z) with y up flips handedness */
  for (int side = 0; side < 2; side++) {
    V3 nrm = side ? v3scale(up, -1) : up;
    int base = m->nv;
    for (int i = 0; i < n; i++) vx(m, xf, P[i][side], nrm);
    for (int i = 1; i < n - 1; i++) {
      int flip = (side == 0) != ccw_up;
      if (flip) md_tri(m, base, base + i + 1, base + i); else md_tri(m, base, base + i, base + i + 1);
    }
  }
  for (int i = 0; i < n; i++) {
    int j = (i + 1) % n;
    V3 e = v3sub(P[j][0], P[i][0]);
    V3 nrm = v3norm(v3cross(e, up));
    if (!ccw_up) nrm = v3scale(nrm, -1);
    int b = m->nv;
    vx(m, xf, P[i][0], nrm); vx(m, xf, P[j][0], nrm); vx(m, xf, P[j][1], nrm); vx(m, xf, P[i][1], nrm);
    /* winding: outward normal */
    V3 fn = v3cross(v3sub(P[j][0], P[i][0]), v3sub(P[j][1], P[i][0]));
    if (v3dot(fn, nrm) > 0) { md_tri(m, b, b + 1, b + 2); md_tri(m, b, b + 2, b + 3); }
    else { md_tri(m, b, b + 2, b + 1); md_tri(m, b, b + 3, b + 2); }
  }
}

void geom_lathe(MeshData *m, const float (*pr)[2], int n, int seg, int cap_b, int cap_t, M4 xf) {
  int v0 = m->nv;
  for (int i = 0; i < n; i++) {
    /* profile normal from neighbouring points */
    float dr = pr[i < n - 1 ? i + 1 : i][0] - pr[i > 0 ? i - 1 : i][0];
    float dy = pr[i < n - 1 ? i + 1 : i][1] - pr[i > 0 ? i - 1 : i][1];
    float nr = dy, ny = -dr, l = sqrtf(nr * nr + ny * ny); if (l > 0) { nr /= l; ny /= l; }
    for (int j = 0; j < seg; j++) {
      float th = (float)j / seg * 2 * PI_F, c = cosf(th), s = sinf(th);
      vx(m, xf, v3(pr[i][0] * c, pr[i][1], pr[i][0] * s), v3(nr * c, ny, nr * s));
    }
  }
  for (int i = 0; i < n - 1; i++)
    for (int j = 0; j < seg; j++) {
      int a = v0 + i * seg + j, b = v0 + i * seg + (j + 1) % seg, c = v0 + (i + 1) * seg + j, d = v0 + (i + 1) * seg + (j + 1) % seg;
      md_tri(m, a, c, b); md_tri(m, b, c, d);
    }
  for (int e = 0; e < 2; e++) {
    if (!(e ? cap_t : cap_b)) continue;
    int i = e ? n - 1 : 0;
    V3 nrm = v3(0, e ? 1.f : -1.f, 0);
    int ci = vx(m, xf, v3(0, pr[i][1], 0), nrm), b = m->nv;
    for (int j = 0; j < seg; j++) {
      float th = (float)j / seg * 2 * PI_F;
      vx(m, xf, v3(pr[i][0] * cosf(th), pr[i][1], pr[i][0] * sinf(th)), nrm);
    }
    for (int j = 0; j < seg; j++) {
      if (e) md_tri(m, ci, b + (j + 1) % seg, b + j); else md_tri(m, ci, b + j, b + (j + 1) % seg);
    }
  }
}

void geom_cylinder(MeshData *m, float rb, float rt, float h, int seg, int caps, M4 xf) {
  const float pr[2][2] = { { rb, -h / 2 }, { rt, h / 2 } };
  geom_lathe(m, pr, 2, seg, caps, caps && rt > 0, xf);
}

void geom_capsule(MeshData *m, float r, float len, int seg, M4 xf) {
  float pr[18][2]; int n = 0;
  for (int i = 0; i <= 8; i++) { float a = -PI_F / 2 + i * (PI_F / 2) / 8; pr[n][0] = r * cosf(a); pr[n][1] = -len / 2 + r * sinf(a); n++; }
  for (int i = 0; i <= 8; i++) { float a = i * (PI_F / 2) / 8; pr[n][0] = r * cosf(a); pr[n][1] = len / 2 + r * sinf(a); n++; }
  pr[0][0] = 0.0001f; pr[n - 1][0] = 0.0001f;
  geom_lathe(m, (const float (*)[2])pr, n, seg, 0, 0, xf);
}

void geom_ellipsoid(MeshData *m, V3 c, V3 rad, int seg, int rings, M4 xf) {
  int v0 = m->nv;
  for (int i = 0; i <= rings; i++) {
    float ph = -PI_F / 2 + PI_F * i / rings;
    for (int j = 0; j <= seg; j++) {
      float th = 2 * PI_F * j / seg;
      V3 u = v3(cosf(ph) * cosf(th), sinf(ph), cosf(ph) * sinf(th));
      V3 p = v3add(c, v3(u.x * rad.x, u.y * rad.y, u.z * rad.z));
      V3 n = v3norm(v3(u.x / rad.x, u.y / rad.y, u.z / rad.z));
      vx(m, xf, p, n);
    }
  }
  for (int i = 0; i < rings; i++)
    for (int j = 0; j < seg; j++) {
      int a = v0 + i * (seg + 1) + j, b = a + 1, cc = a + seg + 1, d = cc + 1;
      md_tri(m, a, cc, b); md_tri(m, b, cc, d);
    }
}

void geom_box(MeshData *m, V3 s, M4 xf) {
  const float r[4][2] = { { -s.x / 2, -s.z / 2 }, { s.x / 2, -s.z / 2 }, { s.x / 2, s.z / 2 }, { -s.x / 2, s.z / 2 } };
  geom_prism(m, r, 4, s.y, 'y', xf);
}

void geom_uv_quad(MeshData *m, float w, float h, M4 xf, float u0, float v0, float u1, float v1) {
  int b = m->nv;
  md_vertex(m, m4point(xf, v3(-w / 2, -h / 2, 0)), v3(u0, v1, 0));
  md_vertex(m, m4point(xf, v3(w / 2, -h / 2, 0)), v3(u1, v1, 0));
  md_vertex(m, m4point(xf, v3(w / 2, h / 2, 0)), v3(u1, v0, 0));
  md_vertex(m, m4point(xf, v3(-w / 2, h / 2, 0)), v3(u0, v0, 0));
  md_tri(m, b, b + 1, b + 2); md_tri(m, b, b + 2, b + 3);
}

M4 xf_alongx(void) { return m4rotz(-PI_F / 2); }
