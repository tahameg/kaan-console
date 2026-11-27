#include "models.h"
#include "geom.h"
#include "font.h"
#include "obj.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <float.h>

/* ---------------- builder: one mesh per (material, group); props get their own ---------------- */
typedef struct { MeshData md; MatId mat; GroupId grp; int spin; V3 pivot; } PB;
typedef struct { PB p[48]; int n; } Builder;

static MeshData *get(Builder *b, MatId mat, GroupId grp) {
  for (int i = 0; i < b->n; i++)
    if (!b->p[i].spin && b->p[i].mat == mat && b->p[i].grp == grp && b->p[i].md.nv < 60000) return &b->p[i].md;
  if (b->n >= 48) { fprintf(stderr, "model: too many parts\n"); exit(1); }
  PB *p = &b->p[b->n++]; memset(p, 0, sizeof *p); p->mat = mat; p->grp = grp;
  return &p->md;
}
static MeshData *spin_part(Builder *b, MatId mat, V3 pivot) {
  PB *p = &b->p[b->n++]; memset(p, 0, sizeof *p); p->mat = mat; p->grp = GRP_PROP; p->spin = 1; p->pivot = pivot;
  return &p->md;
}

static M4 T(float x, float y, float z) { return m4translate(v3(x, y, z)); }
#define MUL(a, b) m4mul((a), (b))

static void finish(Builder *b, Model *m, V3 nose, float target) {
  /* bounds over every part (components included, as in the web demo) */
  V3 lo = v3(FLT_MAX, FLT_MAX, FLT_MAX), hi = v3(-FLT_MAX, -FLT_MAX, -FLT_MAX);
  for (int i = 0; i < b->n; i++)
    for (int k = 0; k < b->p[i].md.nv; k++) {
      float *v = b->p[i].md.v + 6 * k;
      lo = v3(fminf(lo.x, v[0]), fminf(lo.y, v[1]), fminf(lo.z, v[2]));
      hi = v3(fmaxf(hi.x, v[0]), fmaxf(hi.y, v[1]), fmaxf(hi.z, v[2]));
    }
  m->center = v3scale(v3add(lo, hi), 0.5f);
  float r = v3len(v3sub(hi, lo)) * 0.5f;
  m->scale = target / r;
  m->radius = target;
  m->bmin = v3scale(v3sub(lo, m->center), m->scale);
  m->bmax = v3scale(v3sub(hi, m->center), m->scale);
  m->top_extent = fmaxf(m->bmax.x - m->bmin.x, m->bmax.z - m->bmin.z);
  m->nose = v3scale(v3sub(nose, m->center), m->scale);
  static const GroupId comp_grp[COMP_COUNT] = { GRP_WEAPONS, GRP_ENGINE, GRP_RADAR, GRP_FUEL };
  for (int c = 0; c < COMP_COUNT; c++) {
    V3 a = v3(FLT_MAX, FLT_MAX, FLT_MAX), z = v3(-FLT_MAX, -FLT_MAX, -FLT_MAX);
    for (int i = 0; i < b->n; i++) {
      if (b->p[i].grp != comp_grp[c]) continue;
      for (int k = 0; k < b->p[i].md.nv; k++) {
        float *v = b->p[i].md.v + 6 * k;
        a = v3(fminf(a.x, v[0]), fminf(a.y, v[1]), fminf(a.z, v[2]));
        z = v3(fmaxf(z.x, v[0]), fmaxf(z.y, v[1]), fmaxf(z.z, v[2]));
      }
    }
    m->anchor[c] = v3scale(v3sub(v3scale(v3add(a, z), 0.5f), m->center), m->scale);
    m->anchor_r[c] = v3len(v3sub(z, a)) * 0.5f * m->scale;
  }
  m->nparts = 0;
  for (int i = 0; i < b->n; i++) {
    PB *p = &b->p[i];
    if (!p->md.ni) { md_free(&p->md); continue; }
    Part *q = &m->parts[m->nparts++];
    glGenBuffers(1, &q->vbo); glGenBuffers(1, &q->ibo);
    glBindBuffer(GL_ARRAY_BUFFER, q->vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(float) * 6 * p->md.nv, p->md.v, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, q->ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(unsigned short) * p->md.ni, p->md.idx, GL_STATIC_DRAW);
    q->count = p->md.ni; q->mat = p->mat; q->grp = p->grp; q->spin = p->spin; q->pivot = p->pivot;
    q->cpu_v = p->md.v; q->cpu_i = p->md.idx; q->cpu_nv = p->md.nv;   /* ownership moves to the part */
  }
}

M4 model_norm_matrix(const Model *m) { return MUL(m4scale(v3(m->scale, m->scale, m->scale)), m4translate(v3scale(m->center, -1))); }
M4 model_root_matrix(V3 pos, float roll, float pitch) { return MUL(m4translate(pos), MUL(m4rotx(roll), m4rotz(pitch))); }

/* ---------------- shared pieces ---------------- */
static void missile(Builder *b, GroupId g, M4 at, float len, float r) {
  MeshData *md = get(b, MAT_SKIN, g);
  geom_cylinder(md, r, r, len, 16, 1, MUL(at, xf_alongx()));
  geom_cylinder(md, r, 0, r * 4, 16, 0, MUL(at, MUL(T(len / 2 + r * 2, 0, 0), xf_alongx())));
  for (int k = 0; k < 4; k++)
    geom_box(md, v3(r * 3, 0.01f, r * 2.2f), MUL(at, MUL(T(-len / 2 + r * 1.5f, 0, 0), MUL(m4rotx(k * PI_F / 2), T(0, 0, r * 1.1f)))));
}

static void prop(Builder *b, V3 at, float r) {
  MeshData *md = spin_part(b, MAT_PROP, at);
  for (int k = 0; k < 3; k++) geom_box(md, v3(0.04f, r * 2, 0.16f), MUL(T(at.x, at.y, at.z), m4rotx(k * PI_F / 3)));
  geom_cylinder(md, 0.12f, 0, 0.35f, 16, 1, MUL(T(at.x, at.y, at.z), xf_alongx()));
}

/* 3D text quads on a plane (for the tail marking) */
static void text3d(MeshData *md, const char *s, M4 xf, float height) {
  float scale = height / FONT_PX, w = 0;
  for (const char *p = s; *p;) w += font_glyph(utf8_next(&p))->adv * scale;
  float x = -w / 2;
  for (const char *p = s; *p;) {
    const FontGlyph *g = font_glyph(utf8_next(&p));
    if (g->w) {
      float gw = g->w * scale, gh = g->h * scale;
      float cx = x + (g->left + g->w * 0.5f) * scale, cy = (g->top - g->h * 0.5f) * scale - height * 0.35f;
      geom_uv_quad(md, gw, gh, MUL(xf, T(cx, cy, 0)), (float)g->x / FONT_AW, (float)g->y / FONT_AH,
                   (float)(g->x + g->w) / FONT_AW, (float)(g->y + g->h) / FONT_AH);
    }
    x += g->adv * scale;
  }
}

/* ---------------- lead jet ---------------- */
void model_build_jet(Model *m, const char *tail_text, float target) {
  Builder b = { 0 };
  M4 I = m4id();
  static const LoftStation fus[] = {
    { 10.7f, 0.02f, 0.02f, 0.02f, 0.02f }, { 9.8f, 0.3f, 0.24f, 0.2f, 0.06f }, { 8.5f, 0.58f, 0.44f, 0.36f, 0.1f },
    { 6.9f, 0.82f, 0.62f, 0.5f, 0.13f }, { 5.2f, 1.12f, 0.7f, 0.58f, 0.13f }, { 3.4f, 1.62f, 0.66f, 0.66f, 0.1f },
    { 0.4f, 1.82f, 0.6f, 0.68f, 0.08f }, { -3.5f, 1.72f, 0.55f, 0.62f, 0.08f }, { -6.5f, 1.5f, 0.5f, 0.55f, 0.1f },
    { -8.7f, 1.25f, 0.45f, 0.48f, 0.1f }, { -9.7f, 1.12f, 0.42f, 0.42f, 0.1f } };
  /* loft runs nose → tail in the table; reverse so x grows along the rings */
  LoftStation st[11];
  for (int i = 0; i < 11; i++) st[i] = fus[10 - i];
  geom_loft(get(&b, MAT_SKIN, GRP_BODY), st, 11, 72, 40, 3.2f, I);
  geom_ellipsoid(get(&b, MAT_GLASS, GRP_BODY), v3(6.3f, 0.68f, 0), v3(2.1f, 0.56f, 0.56f), 40, 20, I);

  for (int side = -1; side <= 1; side += 2) {
    float s = (float)side;
    const float wing[4][2] = { { 3.0f, 1.5f * s }, { -3.8f, 6.7f * s }, { -5.4f, 6.7f * s }, { -6.9f, 1.5f * s } };
    geom_prism(get(&b, MAT_SKIN, GRP_BODY), wing, 4, 0.12f, 'y', T(0, -0.02f, 0));
    const float stab[4][2] = { { -6.6f, 1.3f * s }, { -8.7f, 3.8f * s }, { -9.5f, 3.8f * s }, { -9.95f, 1.3f * s } };
    geom_prism(get(&b, MAT_SKIN, GRP_BODY), stab, 4, 0.09f, 'y', T(0, 0.02f, 0));
    const float fin[4][2] = { { -5.2f, 0 }, { -7.7f, 3.0f }, { -8.8f, 3.0f }, { -9.45f, 0 } };
    M4 fx = MUL(T(0, 0.42f, s * 1.02f), m4rotx(s * 0.42f));
    geom_prism(get(&b, MAT_SKIN, GRP_BODY), fin, 4, 0.1f, 'z', fx);
    /* tail marking: flag + registration, facing outwards on each fin */
    M4 face = MUL(fx, MUL(T(0, 0, s * 0.072f), side < 0 ? m4roty(PI_F) : m4id()));
    float fxsign = side < 0 ? -1.f : 1.f; /* after the flip, local x runs backwards */
    geom_uv_quad(get(&b, MAT_FLAG, GRP_DECAL), 0.75f, 0.5f, MUL(face, T(fxsign * -7.55f, 1.95f, 0)), 0, 0, 1, 1);
    text3d(get(&b, MAT_TEXT, GRP_DECAL), tail_text, MUL(face, T(fxsign * -7.75f, 1.2f, 0)), 0.42f);
    /* intakes, nozzles, nozzle glow */
    geom_box(get(&b, MAT_DARK, GRP_BODY), v3(0.06f, 0.62f, 0.3f), MUL(T(3.55f, -0.02f, s * 1.68f), m4roty(s * 0.5f)));
    geom_cylinder(get(&b, MAT_DARK, GRP_BODY), 0.52f, 0.44f, 1.1f, 32, 0, MUL(T(-10.1f, 0.1f, s * 0.56f), xf_alongx()));
    geom_cylinder(get(&b, MAT_GLOW, GRP_DECAL), 0.4f, 0.4f, 0.02f, 24, 1, MUL(T(-9.75f, 0.1f, s * 0.56f), xf_alongx()));
    /* internal: engines, saddle + wing tanks */
    geom_cylinder(get(&b, MAT_SKIN, GRP_ENGINE), 0.42f, 0.46f, 7.6f, 32, 1, MUL(T(-5.6f, 0.1f, s * 0.56f), xf_alongx()));
    geom_cylinder(get(&b, MAT_SKIN, GRP_ENGINE), 0.5f, 0.5f, 0.25f, 32, 1, MUL(T(-1.8f, 0.1f, s * 0.56f), xf_alongx()));
    geom_box(get(&b, MAT_SKIN, GRP_FUEL), v3(2.6f, 0.08f, 2.6f), T(-2.4f, -0.02f, s * 3.1f));
    geom_box(get(&b, MAT_SKIN, GRP_FUEL), v3(3.2f, 0.5f, 0.5f), T(-1.6f, 0.45f, s * 1.15f));
  }
  geom_cylinder(get(&b, MAT_SKIN, GRP_RADAR), 0.4f, 0.4f, 0.06f, 40, 1, MUL(T(9.1f, 0.08f, 0), MUL(m4rotz(-0.2f), xf_alongx())));
  geom_box(get(&b, MAT_SKIN, GRP_RADAR), v3(0.9f, 0.42f, 0.6f), T(8.45f, 0.08f, 0));
  geom_capsule(get(&b, MAT_SKIN, GRP_FUEL), 0.42f, 4.6f, 24, MUL(T(1.4f, 0.3f, 0), xf_alongx()));
  const float bay[4][2] = { { 0.26f, 3.6f }, { -0.26f, 3.6f }, { 0.72f, 3.0f }, { -0.72f, 3.0f } };
  for (int i = 0; i < 4; i++) missile(&b, GRP_WEAPONS, T(0.4f, -0.42f, bay[i][0]), bay[i][1], 0.1f);
  finish(&b, m, v3(11.0f, 0.05f, 0), target);
}

/* ---------------- drones and other fighters ---------------- */
static void drone_fuselage(MeshData *md, const DroneShape *s) {
  float L = s->length, R = s->radius, nx = L / 2;
  LoftStation st[6]; int n = 0;
#define ST(X, W, TP, BT, Y) st[n++] = (LoftStation){ X, W, TP, BT, Y }
  if (s->body == BODY_MALE) {
    ST(-nx, R * .18f, R * .2f, R * .18f, R * .2f); ST(nx - L * .8f, R * .4f, R * .45f, R * .35f, R * .15f);
    ST(nx - L * .45f, R * .85f, R * .9f, R * .75f, 0); ST(nx - L * .18f, R, R * 1.05f, R * .9f, 0);
    ST(nx - L * .05f, R * .75f, R * .85f, R * .7f, 0); ST(nx, .02f, .02f, .02f, 0);
    geom_loft(md, st, n, 56, 32, 2.2f, m4id());
  } else if (s->body == BODY_WING) {
    ST(-nx, R * .6f, R * .3f, R * .2f, 0); ST(nx - L * .8f, R * 1.2f, R * .55f, R * .3f, 0);
    ST(nx - L * .45f, R * 1.6f, R * .85f, R * .4f, 0); ST(nx - L * .15f, R * 1.1f, R * .7f, R * .35f, 0);
    ST(nx, .02f, .02f, .02f, 0);
    geom_loft(md, st, n, 48, 32, 2.8f, m4id());
  } else {
    ST(-nx, R * .6f, R * .5f, R * .5f, 0); ST(nx - L * .9f, R * .75f, R * .6f, R * .55f, 0);
    ST(nx - L * .6f, R * 1.05f, R * .85f, R * .65f, 0); ST(nx - L * .3f, R * .95f, R * .9f, R * .6f, 0);
    ST(nx - L * .1f, R * .5f, R * .45f, R * .35f, 0); ST(nx, .02f, .02f, .02f, 0);
    geom_loft(md, st, n, 56, 32, 3.f, m4id());
  }
#undef ST
}

void model_build_drone(Model *m, const DroneShape *s, float target) {
  Builder b = { 0 };
  float L = s->length, R = s->radius, nx = L / 2;
  MeshData *skin = get(&b, MAT_SKIN, GRP_BODY);
  drone_fuselage(skin, s);
  const float wx = s->wing.x, wr = s->wing.root, wt = s->wing.tip, ws = s->wing.span, wsw = s->wing.sweep;
  const float wth = s->wing.thick > 0 ? s->wing.thick : 0.12f;
  for (int side = -1; side <= 1; side += 2) {
    float sd = (float)side;
    const float half[4][2] = { { wx, R * .6f * sd }, { wx - wsw, ws * sd }, { wx - wsw - wt, ws * sd }, { wx - wr, R * .6f * sd } };
    geom_prism(skin, half, 4, wth, 'y', MUL(T(0, s->wing.y, 0), m4rotx(sd * -s->wing.dihedral * -1.f * -1.f)));
  }
  float wing_mid = wx - wr * 0.45f;
  if (s->canard)
    for (int side = -1; side <= 1; side += 2) {
      float sd = (float)side;
      const float c[4][2] = { { nx - L * .22f, R * .7f * sd }, { nx - L * .3f, R * 2.4f * sd }, { nx - L * .34f, R * 2.4f * sd }, { nx - L * .36f, R * .7f * sd } };
      geom_prism(skin, c, 4, 0.07f, 'y', T(0, R * .2f, 0));
    }
  /* tails */
  float tx = -nx + L * .02f, tc = s->tail_chord > 0 ? s->tail_chord : L * .13f, ts = s->tail_span > 0 ? s->tail_span : L * .22f;
#define SURF(span, chord) { { tx + (chord), 0 }, { tx + (chord) - (chord) * .6f, (span) }, { tx + (chord) - (chord) * .6f - (chord) * .55f, (span) }, { tx, 0 } }
  if (s->tail == TAIL_V || s->tail == TAIL_INV_V) {
    float ang = s->tail == TAIL_V ? 0.95f : PI_F - 0.95f;
    const float f[4][2] = SURF(ts * .9f, tc);
    for (int side = -1; side <= 1; side += 2)
      geom_prism(skin, f, 4, 0.07f, 'z', MUL(T(0, s->tail == TAIL_V ? R * .15f : 0, 0), m4rotx(side * ang)));
  }
  if (s->tail == TAIL_TWIN || s->tail == TAIL_CONV || s->tail == TAIL_T) {
    float hy = s->tail == TAIL_T ? ts * .75f + R * .2f : R * .1f;
    for (int side = -1; side <= 1; side += 2) {
      float sd = (float)side;
      const float hs[4][2] = { { tx + tc, R * .3f * sd }, { tx + tc * .5f, ts * sd }, { tx, ts * sd }, { tx, R * .3f * sd } };
      geom_prism(skin, hs, 4, 0.07f, 'y', T(0, hy, 0));
    }
    if (s->tail == TAIL_TWIN) {
      const float f[4][2] = SURF(ts * .7f, tc);
      for (int side = -1; side <= 1; side += 2)
        geom_prism(skin, f, 4, 0.07f, 'z', MUL(T(0, R * .3f, side * R * .7f), m4rotx(side * 0.4f)));
    } else {
      const float f[4][2] = SURF(ts * .78f, tc * 1.1f);
      geom_prism(skin, f, 4, 0.08f, 'z', T(0, R * .2f, 0));
    }
  }
#undef SURF
  /* propulsion */
  if (s->power == POWER_PUSHER) {
    prop(&b, v3(-nx - 0.05f, R * .2f, 0), R * 2.2f);
    geom_box(get(&b, MAT_SKIN, GRP_ENGINE), v3(L * .12f, R * .6f, R * .7f), T(-nx + L * .12f, R * .1f, 0));
  } else if (s->power == POWER_TWIN_PROP) {
    for (int side = -1; side <= 1; side += 2) {
      float z = side * ws * .36f, xn = wx - wsw * .36f - 0.1f, y = s->wing.y - R * .15f;
      geom_capsule(skin, R * .42f, L * .2f, 20, MUL(T(xn - L * .05f, y, z), xf_alongx()));
      prop(&b, v3(xn + L * .08f + L * .1f, y, z), R * 1.9f);
      geom_cylinder(get(&b, MAT_SKIN, GRP_ENGINE), R * .3f, R * .3f, L * .15f, 16, 1, MUL(T(xn - L * .04f, y, z), xf_alongx()));
    }
  } else {
    geom_cylinder(get(&b, MAT_DARK, GRP_BODY), R * .5f, R * .42f, L * .06f, 24, 0, MUL(T(-nx - L * .01f, 0, 0), xf_alongx()));
    if (s->top_intake) geom_box(get(&b, MAT_DARK, GRP_BODY), v3(L * .12f, R * .4f, R * .9f), T(nx - L * .38f, R * .75f, 0));
    geom_cylinder(get(&b, MAT_SKIN, GRP_ENGINE), R * .36f, R * .4f, L * .35f, 24, 1, MUL(T(-nx + L * .2f, 0, 0), xf_alongx()));
  }
  /* sensor / radar */
  if (s->body == BODY_MALE) {
    V3 c = v3(nx - L * .12f, -R * 1.0f, 0);
    geom_ellipsoid(get(&b, MAT_SKIN_DARK, GRP_BODY), c, v3(R * .42f, R * .42f, R * .42f), 24, 12, m4id());
    geom_ellipsoid(get(&b, MAT_SKIN, GRP_RADAR), c, v3(R * .44f, R * .44f, R * .44f), 24, 12, m4id());
  } else {
    geom_cylinder(get(&b, MAT_SKIN, GRP_RADAR), R * .45f, R * .45f, 0.05f, 32, 1, MUL(T(nx - L * .12f, 0, 0), xf_alongx()));
  }
  /* fuel */
  geom_capsule(get(&b, MAT_SKIN, GRP_FUEL), R * .5f, L * .3f, 20, MUL(T(wing_mid, R * .15f, 0), xf_alongx()));
  for (int side = -1; side <= 1; side += 2)
    geom_box(get(&b, MAT_SKIN, GRP_FUEL), v3(wr * .45f, 0.06f, ws * .35f), T(wing_mid, s->wing.y, side * (R * .6f + ws * .25f)));
  /* payload */
  if (s->internal_bay) {
    for (int side = -1; side <= 1; side += 2) missile(&b, GRP_WEAPONS, T(wing_mid + 0.3f, -R * .35f, side * .4f * R), L * .22f, R * .13f);
  } else {
    int hp = s->hardpoints ? s->hardpoints : 2;
    for (int i = 0; i < hp; i++) {
      int side = i % 2 ? -1 : 1, k = i / 2;
      float z = side * (R * .9f + ws * (.22f + k * .17f));
      missile(&b, GRP_WEAPONS, T(wing_mid + 0.2f, s->wing.y - 0.35f, z), L * .12f, fmaxf(0.07f, R * .12f));
      geom_box(get(&b, MAT_SKIN, GRP_WEAPONS), v3(L * .06f, 0.25f, 0.04f), T(wing_mid + 0.2f, s->wing.y - 0.16f, z));
    }
  }
  /* manned fighters */
  if (s->canopy_len > 0)
    geom_ellipsoid(get(&b, MAT_GLASS, GRP_BODY), v3(nx - L * s->canopy_at, R * .62f, 0), v3(L * s->canopy_len, R * .5f, R * .48f), 32, 16, m4id());
  if (s->chin_intake) geom_box(get(&b, MAT_DARK, GRP_BODY), v3(L * .1f, R * .55f, R * .95f), T(nx - L * .34f, -R * .72f, 0));
  finish(&b, m, v3(nx + 0.15f, 0, 0), target);
}

/* ---------------- OBJ in / out ---------------- */
static const char *GRP_NAME[GRP_COUNT] = { "body", "decal", "prop", "weapons", "engine", "radar", "fuel" };
static const char *MAT_NAME[MAT_COUNT] = { "skin", "skin_dark", "dark", "glass", "glow", "prop", "flag", "text" };

static void name_to_part(const char *name, MatId *mat, GroupId *grp) {
  char low[128]; size_t i = 0;
  for (; name[i] && i < sizeof low - 1; i++) low[i] = (char)(name[i] >= 'A' && name[i] <= 'Z' ? name[i] + 32 : name[i]);
  low[i] = 0;
  *grp = GRP_BODY;
  for (int g = GRP_COUNT - 1; g > 0; g--) if (strstr(low, GRP_NAME[g])) { *grp = (GroupId)g; break; }
  *mat = MAT_SKIN;
  if (strstr(low, "skin_dark")) *mat = MAT_SKIN_DARK;
  else if (strstr(low, "glass") || strstr(low, "canopy")) *mat = MAT_GLASS;
  else if (strstr(low, "glow")) *mat = MAT_GLOW;
  else if (strstr(low, "dark")) *mat = MAT_DARK;
  else if (*grp == GRP_PROP || strstr(low, "prop")) *mat = MAT_PROP;
}

typedef struct { Builder *b; V3 nose; } ObjCtx;
static void obj_tri(void *vctx, const char *name, const V3 p[3], const V3 n[3], int has_n) {
  ObjCtx *c = vctx;
  MatId mat; GroupId grp;
  name_to_part(name, &mat, &grp);
  MeshData *md = get(c->b, mat, grp);
  V3 fn = v3norm(v3cross(v3sub(p[1], p[0]), v3sub(p[2], p[0])));
  int base = md->nv;
  for (int k = 0; k < 3; k++) {
    md_vertex(md, p[k], has_n ? v3norm(n[k]) : fn);
    if (p[k].x > c->nose.x) c->nose = p[k];
  }
  md_tri(md, base, base + 1, base + 2);
}

int model_load_obj(Model *m, const char *path, float target) {
  Builder b = { 0 };
  ObjCtx c = { &b, v3(-1e30f, 0, 0) };
  if (obj_read(path, obj_tri, &c)) return 1;
  int any = 0;
  for (int i = 0; i < b.n; i++) any |= b.p[i].md.ni > 0;
  if (!any) return 1;
  finish(&b, m, v3(c.nose.x, c.nose.y, 0), target);
  return 0;
}

int model_export_obj(const Model *m, const char *path) {
  FILE *f = fopen(path, "w");
  if (!f) return 1;
  fprintf(f, "# exported by kaan-console (model space, +x forward, +y up)\n");
  int base = 1;
  for (int i = 0; i < m->nparts; i++) {
    const Part *p = &m->parts[i];
    if (p->mat == MAT_FLAG || p->mat == MAT_TEXT || !p->cpu_v) continue;
    fprintf(f, "o %s.%s\n", GRP_NAME[p->grp], MAT_NAME[p->mat]);
    for (int k = 0; k < p->cpu_nv; k++) fprintf(f, "v %.5f %.5f %.5f\n", p->cpu_v[6 * k], p->cpu_v[6 * k + 1], p->cpu_v[6 * k + 2]);
    for (int k = 0; k < p->cpu_nv; k++) fprintf(f, "vn %.4f %.4f %.4f\n", p->cpu_v[6 * k + 3], p->cpu_v[6 * k + 4], p->cpu_v[6 * k + 5]);
    for (int k = 0; k < p->count; k += 3) {
      int a = base + p->cpu_i[k], bb = base + p->cpu_i[k + 1], cc = base + p->cpu_i[k + 2];
      fprintf(f, "f %d//%d %d//%d %d//%d\n", a, a, bb, bb, cc, cc);
    }
    base += p->cpu_nv;
  }
  fclose(f);
  return 0;
}
