/* Small vector / matrix helpers (column-major 4x4, like GL). */
#pragma once
#include <math.h>
#include <string.h>

#define PI_F 3.14159265358979f
#define DEG(x) ((x) * (PI_F / 180.f))

typedef struct { float x, y, z; } V3;
typedef struct { float m[16]; } M4;

static inline V3 v3(float x, float y, float z) { V3 r = { x, y, z }; return r; }
static inline V3 v3add(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 v3sub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V3 v3scale(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline float v3dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V3 v3cross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline float v3len(V3 a) { return sqrtf(v3dot(a, a)); }
static inline V3 v3norm(V3 a) { float l = v3len(a); return l > 1e-9f ? v3scale(a, 1.f / l) : a; }
static inline V3 v3lerp(V3 a, V3 b, float t) { return v3(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static inline M4 m4id(void) { M4 r; memset(&r, 0, sizeof r); r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1; return r; }
static inline M4 m4mul(M4 a, M4 b) {
  M4 r;
  for (int c = 0; c < 4; c++)
    for (int rr = 0; rr < 4; rr++) {
      float s = 0;
      for (int k = 0; k < 4; k++) s += a.m[k * 4 + rr] * b.m[c * 4 + k];
      r.m[c * 4 + rr] = s;
    }
  return r;
}
static inline M4 m4translate(V3 t) { M4 r = m4id(); r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z; return r; }
static inline M4 m4scale(V3 s) { M4 r = m4id(); r.m[0] = s.x; r.m[5] = s.y; r.m[10] = s.z; return r; }
static inline M4 m4rotx(float a) { M4 r = m4id(); float c = cosf(a), s = sinf(a); r.m[5] = c; r.m[6] = s; r.m[9] = -s; r.m[10] = c; return r; }
static inline M4 m4roty(float a) { M4 r = m4id(); float c = cosf(a), s = sinf(a); r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c; return r; }
static inline M4 m4rotz(float a) { M4 r = m4id(); float c = cosf(a), s = sinf(a); r.m[0] = c; r.m[1] = s; r.m[4] = -s; r.m[5] = c; return r; }
static inline V3 m4point(M4 a, V3 p) {
  return v3(a.m[0] * p.x + a.m[4] * p.y + a.m[8] * p.z + a.m[12],
            a.m[1] * p.x + a.m[5] * p.y + a.m[9] * p.z + a.m[13],
            a.m[2] * p.x + a.m[6] * p.y + a.m[10] * p.z + a.m[14]);
}
static inline V3 m4dir(M4 a, V3 p) {
  return v3(a.m[0] * p.x + a.m[4] * p.y + a.m[8] * p.z, a.m[1] * p.x + a.m[5] * p.y + a.m[9] * p.z,
            a.m[2] * p.x + a.m[6] * p.y + a.m[10] * p.z);
}
/* perspective with a horizontal pixel shift of the projection centre (like THREE's setViewOffset) */
static inline M4 m4perspective(float fovy, float aspect, float n, float f, float shift_ndc) {
  M4 r; memset(&r, 0, sizeof r);
  float t = 1.f / tanf(fovy * 0.5f);
  r.m[0] = t / aspect; r.m[5] = t; r.m[10] = (f + n) / (n - f); r.m[11] = -1; r.m[14] = 2 * f * n / (n - f);
  r.m[8] = -shift_ndc; /* content moves right by shift_ndc */
  return r;
}
static inline M4 m4ortho(float l, float r_, float b, float t, float n, float f) {
  M4 r = m4id();
  r.m[0] = 2 / (r_ - l); r.m[5] = 2 / (t - b); r.m[10] = -2 / (f - n);
  r.m[12] = -(r_ + l) / (r_ - l); r.m[13] = -(t + b) / (t - b); r.m[14] = -(f + n) / (f - n);
  return r;
}
static inline M4 m4lookat(V3 eye, V3 at, V3 up) {
  V3 f = v3norm(v3sub(at, eye)), s = v3norm(v3cross(f, up)), u = v3cross(s, f);
  M4 r = m4id();
  r.m[0] = s.x; r.m[4] = s.y; r.m[8] = s.z;
  r.m[1] = u.x; r.m[5] = u.y; r.m[9] = u.z;
  r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
  r.m[12] = -v3dot(s, eye); r.m[13] = -v3dot(u, eye); r.m[14] = v3dot(f, eye);
  return r;
}
/* world → clip; returns w */
static inline float m4project(M4 vp, V3 p, float *nx, float *ny, float *nz) {
  float x = vp.m[0] * p.x + vp.m[4] * p.y + vp.m[8] * p.z + vp.m[12];
  float y = vp.m[1] * p.x + vp.m[5] * p.y + vp.m[9] * p.z + vp.m[13];
  float z = vp.m[2] * p.x + vp.m[6] * p.y + vp.m[10] * p.z + vp.m[14];
  float w = vp.m[3] * p.x + vp.m[7] * p.y + vp.m[11] * p.z + vp.m[15];
  if (w != 0) { *nx = x / w; *ny = y / w; *nz = z / w; }
  return w;
}
/* normal matrix for rigid + uniform scale transforms: rotation part, normalised in the shader */
static inline void m4normal3(M4 a, float out[9]) {
  out[0] = a.m[0]; out[1] = a.m[1]; out[2] = a.m[2];
  out[3] = a.m[4]; out[4] = a.m[5]; out[5] = a.m[6];
  out[6] = a.m[8]; out[7] = a.m[9]; out[8] = a.m[10];
}
static inline float easeinout(float x) { return x < 0.5f ? 4 * x * x * x : 1 - powf(-2 * x + 2, 3) / 2; }
