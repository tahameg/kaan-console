#include "app.h"
#include "data.h"
#include "scene.h"
#include "ui2d.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W ((float)APP_W)
#define H ((float)APP_H)

/* ---------------- palette ---------------- */
#define C_LINE     rgba(0x2f6fb0, 1)
#define C_LINESOFT rgba(0x468cd2, 0.45f)
#define C_CYAN     rgba(0x19b8ff, 1)
#define C_AMBER    rgba(0xffb02e, 1)
#define C_GREEN    rgba(0x4be39a, 1)
#define C_INK      rgba(0xe9f3ff, 1)
#define C_INK2     rgba(0xb7c8dc, 1)
#define C_INK3     rgba(0x5b7189, 1)
#define C_TITLE    rgba(0xcfeaff, 1)
#define C_VIEW     rgba(0xa9d8ff, 1)
#define C_TRACK    rgba(0x5078aa, 0.28f)
#define C_PANEL    rgba(0x040c18, 0.58f)
#define C_HUD      rgba(0x4dff73, 1)

enum { MODE_OVERVIEW, MODE_STATUS, MODE_WINGMAN, MODE_FLEET };
enum { VIEW_TOP, VIEW_SIDE, VIEW_REAR, VIEW_NOSE };
#define VEH_KAAN (-1)

typedef struct { V3 pos, look, up; float fov, shift; } Pose;

typedef struct { V3 slot; float phase; Model *model; } Fighter;

struct App {
  int mode, view, comp;        /* comp: -1 = none */
  int vehicle;                 /* VEH_KAAN or drone index */
  int fleet_sel;               /* fighter index */
  int hover_hex;               /* -2 none, -1 KAAN, 0.. drone */
  int focus_hex;               /* keyboard focus */
  int hover_btn;               /* hovered menu button id (see hit ids) */
  Model kaan, drones[DRONE_COUNT], others[FIGHTER_COUNT];
  Fighter fighters[FIGHTER_COUNT];
  float time, terrain_offset, prop_angle;
  /* camera */
  Pose cam, from;
  float tt, tdur;
  float orb_az, orb_el, orb_zoom, orb_taz, orb_tel, orb_tzoom;
  Camera3D c3;
  /* pointer */
  int down, dragging; float px, py, drag_moved;
  /* control transfer */
  float transfer_t; int transfer_to; int transfer_done;
  /* panel fade */
  char panel_key[64]; float panel_age;
  float frame_ms;
  int quit;
  /* fleet screen rects */
  float frect[FIGHTER_COUNT][4]; int frect_ok[FIGHTER_COUNT];
};

/* ---------------- helpers ---------------- */
static const Model *subject_model(App *a) {
  if (a->mode == MODE_WINGMAN || a->mode == MODE_FLEET || a->vehicle == VEH_KAAN) return &a->kaan;
  return &a->drones[a->vehicle];
}
static int subject_is_kaan(App *a) { return subject_model(a) == &a->kaan; }
static void telemetry_subject(App *a, Telemetry *t) {
  if (subject_is_kaan(a)) telemetry_jet(a->time, t);
  else telemetry_drone(&DRONES[a->vehicle], a->vehicle, a->time, t);
}
static void telemetry_active(App *a, Telemetry *t) {
  if (a->vehicle == VEH_KAAN) telemetry_jet(a->time, t);
  else telemetry_drone(&DRONES[a->vehicle], a->vehicle, a->time, t);
}
static int orbitable(App *a) {
  return a->mode == MODE_STATUS || a->mode == MODE_FLEET || (a->mode == MODE_OVERVIEW && (a->view == VIEW_SIDE || a->view == VIEW_REAR));
}
static int is_nose(App *a) { return a->mode == MODE_OVERVIEW && a->view == VIEW_NOSE; }

static void retarget(App *a, float dur) {
  a->from = a->cam; a->tt = 0; a->tdur = dur;
  a->orb_az = a->orb_taz = 0; a->orb_el = a->orb_tel = 0; a->orb_zoom = a->orb_tzoom = 1;
}

static int project(App *a, V3 p, float *sx, float *sy) {
  float nx, ny, nz;
  float w = m4project(a->c3.vp, p, &nx, &ny, &nz);
  if (w <= 0) return 0;
  *sx = (nx * 0.5f + 0.5f) * W; *sy = (-ny * 0.5f + 0.5f) * H;
  return 1;
}

/* ---------------- shapes: the menu bells ---------------- */
/* Profile 0..1 → 0..1: flat crown, smooth S-shaped shoulders, horizontal tangent where it meets
 * the screen edge (no corner, unlike a half ellipse). */
static float bell(float t) {
  t = fabsf(t);
  if (t >= 1) return 0;
  return 0.5f * (1 + cosf(PI_F * powf(t, 2.3f)));
}
#define BAR_A 450.f   /* half width */
#define BAR_H 104.f
#define SIDE_A 262.f  /* half height */
#define SIDE_D 150.f
#define SIDE_CY (H * 0.46f)

/* ---------------- hit ids ---------------- */
enum { HIT_NONE = 0, HIT_MAIN = 100, HIT_SIDE = 200, HIT_HEX = 300, HIT_RETURN = 400 };

static const char *MAIN_LABELS[4] = { "OVERVIEW", "STATUS", "WINGMAN", "FLEET" };
static const float MAIN_FX[4] = { -0.6f, -0.2f, 0.2f, 0.6f };
static void main_btn_pos(int i, float *x, float *y) {
  *x = W / 2 + MAIN_FX[i] * BAR_A;
  *y = H - BAR_H * bell(MAIN_FX[i]) * 0.5f + 8;   /* label baseline follows the crown */
}

typedef struct { const char *label, *sub; } SideItem;
static int side_items(App *a, SideItem *out) {
  if (a->mode == MODE_OVERVIEW) {
    out[0] = (SideItem){ "TOP", 0 }; out[1] = (SideItem){ "SIDE", 0 }; out[2] = (SideItem){ "REAR", 0 }; out[3] = (SideItem){ "HUD", "NOSE" };
    return 4;
  }
  if (a->mode == MODE_STATUS) {
    out[0] = (SideItem){ "MÜHİMMAT", 0 }; out[1] = (SideItem){ "MOTOR", 0 };
    out[2] = (SideItem){ a->vehicle == VEH_KAAN ? "RADAR" : DRONES[a->vehicle].sensor_label, 0 }; out[3] = (SideItem){ "YAKIT", 0 };
    return 4;
  }
  if (a->mode == MODE_FLEET) {
    for (int i = 0; i < FIGHTER_COUNT; i++) out[i] = (SideItem){ FIGHTERS[i].callsign, FIGHTERS[i].name };
    return FIGHTER_COUNT;
  }
  return 0;
}
static void side_btn_pos(int i, int n, float *x, float *y) {
  float step = n > 4 ? 0.36f : 0.42f;
  float fy = (i - (n - 1) / 2.f) * step;
  *y = SIDE_CY + fy * SIDE_A + 6;
  *x = W - SIDE_D * bell(fy) * 0.5f;
}
static int side_selected(App *a) {
  if (a->mode == MODE_OVERVIEW) return a->view;
  if (a->mode == MODE_STATUS) return a->comp;
  if (a->mode == MODE_FLEET) return a->fleet_sel;
  return -1;
}

/* ---------------- honeycomb geometry ---------------- */
#define PANEL_X 50.f
#define PANEL_W 430.f
static void hive_geom(float *cx, float *cy, float *r, float *shift) {
  *shift = W * 0.08f;
  *cx = W / 2 + *shift;
  *cy = H * 0.46f;
  float rr = fminf(H * 0.135f, (*cx - (PANEL_X + PANEL_W) - 24) / 4.33f);
  *r = fmaxf(60, fminf(rr, (W - *cx - 20) / 4.33f));
}
static void hex_slot(int i, float r, float *dx, float *dy) {
  float w = sqrtf(3) * r;
  static const float S[8][2] = { { -.5f, -1 }, { .5f, -1 }, { -2, 0 }, { -1, 0 }, { 1, 0 }, { 2, 0 }, { -.5f, 1 }, { .5f, 1 } };
  *dx = S[i][0] * w; *dy = S[i][1] * 1.5f * r;
}
static int in_hex(float x, float y, float cx, float cy, float r) {
  float dx = fabsf(x - cx), dy = fabsf(y - cy);
  return dx <= sqrtf(3) / 2 * r && dy <= r - dx / sqrtf(3);
}
static void hex_points(float cx, float cy, float r, float *p) {
  for (int i = 0; i < 6; i++) { float an = PI_F / 6 + i * PI_F / 3; p[2 * i] = cx + r * cosf(an); p[2 * i + 1] = cy + r * sinf(an); }
}

/* ---------------- camera ---------------- */
static V3 spherical(App *a, V3 target, float az, float el, float dist) {
  float e = clampf(el + a->orb_el, DEG(-14), DEG(84)), z = az + a->orb_az, d = dist * a->orb_zoom;
  return v3add(target, v3(d * cosf(e) * cosf(z), d * sinf(e), d * cosf(e) * sinf(z)));
}
static V3 formation_center(float *radius) {
  V3 c = v3(0, 0, 0);
  for (int i = 0; i < FIGHTER_COUNT; i++) c = v3add(c, v3(FIGHTERS[i].slot[0], FIGHTERS[i].slot[1], FIGHTERS[i].slot[2]));
  c = v3scale(c, 1.f / FIGHTER_COUNT);
  float r = 1;
  for (int i = 0; i < FIGHTER_COUNT; i++)
    r = fmaxf(r, v3len(v3sub(v3(FIGHTERS[i].slot[0], FIGHTERS[i].slot[1], FIGHTERS[i].slot[2]), c)) + 12);
  *radius = r;
  return c;
}
static const V3 COMP_DIR[COMP_COUNT] = { { 0.45f, 1.15f, 0.85f }, { -1, 0.45f, 0.85f }, { 1, 0.35f, 0.95f }, { 0.15f, 1.3f, 0.75f } };

static M4 subject_root(App *a) {
  Telemetry t; telemetry_subject(a, &t);
  return model_root_matrix(v3(0, sinf(a->time * 0.6f) * 0.12f, 0), DEG(t.roll), DEG(t.pitch));
}

static Pose desired_pose(App *a) {
  const Model *m = subject_model(a);
  float R = m->radius;
  V3 base = v3(0, sinf(a->time * 0.6f) * 0.12f, 0);
  Pose p = { v3(0, 0, 0), base, v3(0, 1, 0), 32, W * 0.11f };
  if (a->mode == MODE_WINGMAN) {
    float cx, cy, r, shift; hive_geom(&cx, &cy, &r, &shift);
    float d = (m->top_extent * H) / (4.3f * r * tanf(DEG(16)));
    float wpp = (2 * d * tanf(DEG(16))) / H;
    p.look = v3add(base, v3((cy - H / 2) * wpp, 0, 0));
    p.pos = v3add(p.look, v3(0, d, 0));
    p.up = v3(1, 0, 0);
    p.shift = shift;
    return p;
  }
  if (a->mode == MODE_FLEET) {
    float fr; V3 c = formation_center(&fr);
    p.look = c;
    p.pos = spherical(a, c, DEG(160), DEG(27), fr / sinf(DEG(16)) * 1.05f);
    p.shift = W * 0.07f;
    return p;
  }
  if (a->mode == MODE_STATUS && a->comp >= 0) {
    V3 c = v3add(m->anchor[a->comp], base);
    V3 dir = v3norm(COMP_DIR[a->comp]);
    float dist = fmaxf(m->anchor_r[a->comp] * 4.2f, R * 1.3f);
    p.look = c;
    p.pos = spherical(a, c, atan2f(dir.z, dir.x), asinf(dir.y), dist);
    return p;
  }
  int view = a->mode == MODE_STATUS ? VIEW_SIDE : a->view;
  if (view == VIEW_SIDE) { p.look = v3add(base, v3(0.1f * R, -0.05f * R, 0)); p.pos = spherical(a, p.look, DEG(79), DEG(9), 3.15f * R); }
  if (view == VIEW_REAR) p.pos = spherical(a, p.look, DEG(157), DEG(13), 2.75f * R);
  if (view == VIEW_TOP) { p.pos = v3add(base, v3(0, 4.3f * R, 0)); p.up = v3(1, 0, 0); }
  if (view == VIEW_NOSE) {
    M4 root = subject_root(a);
    p.pos = m4point(root, v3add(m->nose, v3(0.6f, 0, 0)));
    /* look a little below the nose so the terrain ahead fills most of the screen */
    p.look = m4point(root, v3add(m->nose, v3(200, -200 * tanf(DEG(8)), 0)));
    p.up = v3norm(m4dir(root, v3(0, 1, 0)));
    p.fov = 60; p.shift = 0;
  }
  return p;
}

static void update_camera(App *a, float dt) {
  float k = fminf(1, dt * 10);
  a->orb_az += (a->orb_taz - a->orb_az) * k;
  a->orb_el += (a->orb_tel - a->orb_el) * k;
  a->orb_zoom += (a->orb_tzoom - a->orb_zoom) * k;
  Pose d = desired_pose(a);
  if (a->tt < 1) {
    a->tt = fminf(1, a->tt + dt / a->tdur);
    float e = easeinout(a->tt);
    a->cam.pos = v3lerp(a->from.pos, d.pos, e);
    a->cam.look = v3lerp(a->from.look, d.look, e);
    a->cam.up = v3norm(v3lerp(a->from.up, d.up, e));
    a->cam.fov = lerpf(a->from.fov, d.fov, e);
    a->cam.shift = lerpf(a->from.shift, d.shift, e);
  } else a->cam = d;
  a->c3.eye = a->cam.pos;
  a->c3.view = m4lookat(a->cam.pos, a->cam.look, a->cam.up);
  a->c3.proj = m4perspective(DEG(a->cam.fov), W / H, 0.5f, 6000, 2 * a->cam.shift / W);
  a->c3.vp = m4mul(a->c3.proj, a->c3.view);
}

/* ---------------- state changes ---------------- */
static void set_mode(App *a, int mode) {
  if (a->mode == mode) return;
  a->mode = mode; a->comp = -1; a->hover_hex = -2;
  if (mode == MODE_OVERVIEW) a->view = VIEW_SIDE;
  retarget(a, mode == MODE_WINGMAN || mode == MODE_FLEET ? 1.5f : 1.2f);
}
static void take_control(App *a, int veh) {
  if (a->transfer_t > 0 || veh == a->vehicle) return;
  a->transfer_t = 0.0001f; a->transfer_to = veh; a->transfer_done = 0;
}
static void transfer_switch(App *a) {
  a->vehicle = a->transfer_to;
  a->mode = MODE_OVERVIEW; a->view = VIEW_SIDE; a->comp = -1; a->hover_hex = -2;
  float R = subject_model(a)->radius;
  a->cam.pos = v3(0, 4.3f * R, 0); a->cam.look = v3(0, 0, 0); a->cam.up = v3(1, 0, 0); a->cam.fov = 32; a->cam.shift = W * 0.08f;
  retarget(a, 1.4f);
}
static void side_click(App *a, int i) {
  if (a->mode == MODE_OVERVIEW) {
    if (a->view == i) return;
    float dur = (i == VIEW_NOSE || a->cam.fov > 40) ? 1.5f : 1.2f;
    a->view = i; retarget(a, dur);
  } else if (a->mode == MODE_STATUS) {
    a->comp = a->comp == i ? -1 : i;   /* click again = back to general */
    retarget(a, 1.1f);
  } else if (a->mode == MODE_FLEET) a->fleet_sel = i;
}
static void hex_click(App *a, int h) {
  if (h == a->vehicle) set_mode(a, MODE_OVERVIEW);
  else take_control(a, h);
}

/* ---------------- hit testing ---------------- */
static float hex_r_for_return(void) { return 58; }
#define RET_X 92.f
#define RET_Y 806.f

static int hit_test(App *a, float x, float y) {
  if (a->transfer_t > 0) return HIT_NONE;
  if (a->vehicle != VEH_KAAN && in_hex(x, y, RET_X, RET_Y, hex_r_for_return())) return HIT_RETURN;
  for (int i = 0; i < 4; i++) {
    float bx, by; main_btn_pos(i, &bx, &by);
    float w = ui_text_width(21, 0.6f, MAIN_LABELS[i]) + 34;
    if (fabsf(x - bx) < w / 2 && y > by - 30 && y < by + 14) return HIT_MAIN + i;
  }
  SideItem it[8]; int n = side_items(a, it);
  for (int i = 0; i < n; i++) {
    float bx, by; side_btn_pos(i, n, &bx, &by);
    float w = ui_text_width(18, 0.5f, it[i].label) + 30;
    if (fabsf(x - bx) < w / 2 && y > by - 26 && y < by + (it[i].sub ? 22 : 10)) return HIT_SIDE + i;
  }
  if (a->mode == MODE_WINGMAN) {
    float cx, cy, r, sh; hive_geom(&cx, &cy, &r, &sh);
    if (a->vehicle != VEH_KAAN && in_hex(x, y, cx, cy, r - 5)) return HIT_HEX + 99; /* KAAN in the centre */
    for (int i = 0; i < DRONE_COUNT; i++) {
      float dx, dy; hex_slot(i, r, &dx, &dy);
      if (in_hex(x, y, cx + dx, cy + dy, r - 5)) return HIT_HEX + i;
    }
  }
  return HIT_NONE;
}
static int pick_fighter(App *a, float x, float y) {
  int best = -1; float best_a = 1e30f;
  for (int i = 0; i < FIGHTER_COUNT; i++) {
    if (!a->frect_ok[i]) continue;
    float *r = a->frect[i];
    if (x < r[0] - 8 || x > r[2] + 8 || y < r[1] - 8 || y > r[3] + 8) continue;
    float ar = (r[2] - r[0]) * (r[3] - r[1]);
    if (ar < best_a) { best_a = ar; best = i; }
  }
  return best;
}
static void activate(App *a, int hit) {
  if (hit == HIT_RETURN) take_control(a, VEH_KAAN);
  else if (hit >= HIT_MAIN && hit < HIT_MAIN + 4) set_mode(a, hit - HIT_MAIN);
  else if (hit >= HIT_SIDE && hit < HIT_SIDE + 8) side_click(a, hit - HIT_SIDE);
  else if (hit == HIT_HEX + 99) take_control(a, VEH_KAAN);
  else if (hit >= HIT_HEX && hit < HIT_HEX + DRONE_COUNT) hex_click(a, hit - HIT_HEX);
}
static void update_hover(App *a, float x, float y) {
  a->hover_btn = hit_test(a, x, y);
  if (a->mode == MODE_WINGMAN) {
    if (a->hover_btn == HIT_HEX + 99) a->hover_hex = -1;
    else if (a->hover_btn >= HIT_HEX && a->hover_btn < HIT_HEX + DRONE_COUNT) a->hover_hex = a->hover_btn - HIT_HEX;
    else if (a->focus_hex < -1) a->hover_hex = -2;
  }
}

void app_event(App *a, const PlatformEvent *ev) {
  switch (ev->type) {
    case EV_QUIT: a->quit = 1; break;
    case EV_POINTER_DOWN:
      a->down = 1; a->px = ev->x; a->py = ev->y; a->drag_moved = 0;
      a->dragging = hit_test(a, ev->x, ev->y) == HIT_NONE;
      break;
    case EV_POINTER_MOVE: {
      float dx = ev->x - a->px, dy = ev->y - a->py;
      a->px = ev->x; a->py = ev->y;
      if (a->down) {
        a->drag_moved += fabsf(dx) + fabsf(dy);
        if (a->dragging && orbitable(a)) {
          a->orb_taz += dx * 0.006f;
          a->orb_tel = clampf(a->orb_tel + dy * 0.004f, DEG(-40), DEG(80));
        }
      } else { a->focus_hex = -2; update_hover(a, ev->x, ev->y); }
      break;
    }
    case EV_POINTER_UP:
      if (a->down && a->drag_moved < 6) {
        int hit = hit_test(a, ev->x, ev->y);
        if (hit != HIT_NONE) activate(a, hit);
        else if (a->mode == MODE_FLEET) { int f = pick_fighter(a, ev->x, ev->y); if (f >= 0) a->fleet_sel = f; }
      }
      a->down = 0; a->dragging = 0;
      break;
    case EV_WHEEL:
      if (orbitable(a)) a->orb_tzoom = clampf(a->orb_tzoom * expf(ev->wheel * 0.12f), 0.35f, 2.6f);
      break;
    case EV_KEY_DOWN:
      if (ev->key >= KEY_1 && ev->key <= KEY_4) set_mode(a, ev->key - KEY_1);
      if (ev->key == KEY_ESCAPE) {
        if (a->mode == MODE_STATUS && a->comp >= 0) { a->comp = -1; retarget(a, 1.1f); }
        else if (a->vehicle != VEH_KAAN) take_control(a, VEH_KAAN);
      }
      if (a->mode == MODE_WINGMAN && ev->key >= KEY_LEFT && ev->key <= KEY_DOWN) {
        /* walk the cells: nearest cell in the pressed direction */
        float cx, cy, r, sh; hive_geom(&cx, &cy, &r, &sh);
        int cur = a->focus_hex >= 0 ? a->focus_hex : -1;
        float ox = 0, oy = 0; if (cur >= 0) hex_slot(cur, r, &ox, &oy);
        float dirx = ev->key == KEY_LEFT ? -1.f : ev->key == KEY_RIGHT ? 1.f : 0, diry = ev->key == KEY_UP ? -1.f : ev->key == KEY_DOWN ? 1.f : 0;
        int best = -1; float bs = 1e30f;
        for (int i = 0; i < DRONE_COUNT; i++) {
          if (i == cur) continue;
          float dx, dy; hex_slot(i, r, &dx, &dy); dx -= ox; dy -= oy;
          float along = dx * dirx + dy * diry;
          if (along <= 1) continue;
          float s = along + fabsf(dx * diry - dy * dirx) * 2;
          if (s < bs) { bs = s; best = i; }
        }
        if (best < 0 && cur < 0) best = 0;
        if (best >= 0) { a->focus_hex = best; a->hover_hex = best; }
      }
      if (a->mode == MODE_WINGMAN && ev->key == KEY_ENTER && a->focus_hex >= 0) hex_click(a, a->focus_hex);
      break;
    default: break;
  }
}

/* ======================= drawing ======================= */
static char sbuf[256];
#define FMT(...) (snprintf(sbuf, sizeof sbuf, __VA_ARGS__), sbuf)

/* ---------------- left panel (dry run measures, second run draws) ---------------- */
typedef struct { float x, y, w; int draw; float alpha; } Pen;
static Col pa(Pen *p, Col c) { return col_alpha(c, p->alpha); }
static void p_text(Pen *p, float x, float y, float size, Col c, int align, const char *s) { if (p->draw) ui_text_ex(x, y, size, size * 0.04f, pa(p, c), align, s); }
static void p_bar(Pen *p, float x, float y, float w, float pct, Col c) {
  if (!p->draw) return;
  ui_rect(x, y, w, 9, pa(p, C_TRACK));
  ui_rect(x, y, w * clampf(pct, 0, 100) / 100, 9, pa(p, c));
}
static void p_head(Pen *p, const char *title, const char *sub, const char *view, const char *vsub) {
  p_text(p, p->x, p->y + 22, 22, C_TITLE, ALIGN_LEFT, title);
  p_text(p, p->x, p->y + 42, 12.5f, C_INK2, ALIGN_LEFT, sub);
  if (view) {
    float vx = p->x + fmaxf(fmaxf(ui_text_width(22, 0.9f, title) + 44, ui_text_width(12.5f, 0.5f, sub) + 22), p->w * 0.42f);
    p_text(p, vx, p->y + 24, 24, C_VIEW, ALIGN_LEFT, view);
    if (vsub) p_text(p, vx, p->y + 42, 11.5f, C_INK2, ALIGN_LEFT, vsub);
  }
  p->y += 62;
}
/* one grid cell: [top label] / label value / [bar] */
typedef struct { const char *top, *lab, *val; float pct; Col bar; int full; Col valc; } Cell;
static Cell CL(const char *lab, const char *val, float pct) { Cell c = { 0, lab, val, pct, C_CYAN, 0, C_INK }; return c; }
static float p_cell(Pen *p, float x, float y, float w, const Cell *c) {
  float h = 0;
  if (c->top) { p_text(p, x, y + 14, 14, C_INK, ALIGN_LEFT, c->top); h += 18; }
  float lw = ui_text_width(12.5f, 0.5f, c->lab);
  p_text(p, x, y + h + 19, 12.5f, C_INK2, ALIGN_LEFT, c->lab);
  p_text(p, x + lw + 14, y + h + 20, 20, c->valc.a > 0 ? c->valc : C_INK, ALIGN_LEFT, c->val);
  h += 27;
  if (c->pct >= 0) { p_bar(p, x, y + h, w, c->pct, c->bar); h += 17; }
  return h + 4;
}
static void p_grid(Pen *p, Cell *cells, int n) {
  float colw = (p->w - 34) / 2;
  for (int i = 0; i < n;) {
    if (cells[i].full) { p->y += p_cell(p, p->x, p->y, p->w, &cells[i]); i++; continue; }
    float h0 = p_cell(p, p->x, p->y, colw, &cells[i]);
    float h1 = (i + 1 < n && !cells[i + 1].full) ? p_cell(p, p->x + colw + 34, p->y, colw, &cells[i + 1]) : 0;
    p->y += fmaxf(h0, h1);
    i += (i + 1 < n && !cells[i + 1].full) ? 2 : 1;
  }
}
static void p_slider(Pen *p, const char *l1, const char *l2, float v, float lo, float hi) {
  float y = p->y + 16;
  if (l1) p_text(p, p->x, y, 12.5f, C_INK2, ALIGN_LEFT, l1);
  p_text(p, p->x + 70, y, 12.5f, C_INK2, ALIGN_LEFT, l2);
  float sx = p->x + 136, sw = p->w - 136 - 64;
  if (p->draw) {
    ui_rect(sx, y - 9, sw, 9, pa(p, C_TRACK));
    ui_rect(sx + sw * clampf((v - lo) / (hi - lo), 0, 1) - 1.5f, y - 10, 3, 11, pa(p, C_CYAN));
  }
  p_text(p, p->x + p->w, y + 2, 19, C_INK, ALIGN_RIGHT, FMT("%.1f", v));
  p->y += 26;
}
static void p_list(Pen *p, const char *k, const char *v, const char *s, int warn) {
  float y = p->y + 19;
  p_text(p, p->x, y, 14, C_INK2, ALIGN_LEFT, k);
  p_text(p, p->x + 84, y, 14, C_INK, ALIGN_LEFT, v);
  p_text(p, p->x + p->w, y, 14, warn ? C_AMBER : C_GREEN, ALIGN_RIGHT, s);
  if (p->draw) ui_rect(p->x, p->y + 28, p->w, 1, pa(p, rgba(0x468cd2, 0.18f)));
  p->y += 29;
}
static void p_chip(Pen *p, float *x, const char *s, int warn) {
  float w = ui_text_width(11.5f, 0.9f, s) + 16;
  if (p->draw) {
    ui_rect_stroke(*x, p->y, w, 20, 1, pa(p, warn ? C_AMBER : C_LINE));
    ui_text_ex(*x + 8, p->y + 14.5f, 11.5f, 0.9f, pa(p, warn ? C_AMBER : C_CYAN), ALIGN_LEFT, s);
  }
  *x += w + 10;
}
static void p_note(Pen *p, const char *s) { p->y += 8; p_text(p, p->x, p->y + 12, 11, C_INK3, ALIGN_LEFT, s); p->y += 18; }
static void p_scope(Pen *p, float t) {
  float cx = p->x + p->w / 2, cy = p->y + 140, R = 130;
  if (p->draw) {
    float pts[2 * 40]; int n = 0;
    pts[n++] = cx; pts[n++] = cy;
    for (int i = 0; i <= 18; i++) { float an = DEG(-90 - 58 + i * 116.f / 18); pts[n++] = cx + cosf(an) * R; pts[n++] = cy + sinf(an) * R; }
    for (int i = 1; i + 1 < n / 2; i++) ui_tri(cx, cy, pts[2 * i], pts[2 * i + 1], pts[2 * i + 2], pts[2 * i + 3], pa(p, rgba(0x19b8ff, 0.05f)));
    ui_polyline(pts, n / 2, 1, pa(p, C_LINE), 1);
    float in[2 * 20]; int m = 0;
    for (int i = 0; i <= 18; i++) { float an = DEG(-90 - 58 + i * 116.f / 18); in[m++] = cx + cosf(an) * R * 0.5f; in[m++] = cy + sinf(an) * R * 0.5f; }
    ui_dashed(in, m / 2, 1, 3, 5, pa(p, C_LINE), 0);
    float sw = sinf(t * 0.98f) * 58; /* sweep */
    ui_line(cx, cy, cx + sinf(DEG(sw)) * R, cy - cosf(DEG(sw)) * R, 2, pa(p, col_alpha(C_CYAN, 0.8f)));
    static const float bl[6][2] = { { -.35f, -.6f }, { .2f, -.75f }, { .45f, -.45f }, { -.1f, -.35f }, { -.5f, -.3f }, { .15f, -.5f } };
    for (int i = 0; i < 6; i++) ui_rect_stroke(cx + bl[i][0] * R - 3.5f, cy + bl[i][1] * R - 3.5f, 7, 7, 1.4f, pa(p, C_AMBER));
  }
  p->y += 148;
}

static float pct(float v, float lo, float hi) { return clampf((v - lo) / (hi - lo) * 100, 0, 100); }
static const char *VIEW_NAMES[4][2] = { { "TOP", "/ X-Z ANGLE" }, { "SIDE", "/ Y-Z ANGLE" }, { "REAR", "/ X-Y ANGLE" }, { "NOSE", "/ HUD" } };

/* strings that must outlive one FMT call inside a cell list */
static char cb[24][48];
static const char *S(int i, const char *fmt, double v) { snprintf(cb[i], sizeof cb[i], fmt, v); return cb[i]; }

static void panel_content(App *a, Pen *p, const char **key) {
  Telemetry t; telemetry_active(a, &t);
  const DroneInfo *d = a->vehicle == VEH_KAAN ? NULL : &DRONES[a->vehicle];
  if (a->mode == MODE_OVERVIEW) {
    *key = VIEW_NAMES[a->view][0];
    if (!d) {
      p_head(p, "JET STATUS", "KAAN-T01  SN 004", VIEW_NAMES[a->view][0], VIEW_NAMES[a->view][1]);
      Cell c[] = { CL("ALT FT", S(0, "%.0f", t.alt), -1), CL("SPD KT", S(1, "%.0f", t.spd), -1),
                   CL("HDG", S(2, "%03.0f°", t.hdg), -1), CL("MACH", S(3, "%.2f", t.mach), -1),
                   CL("G", S(4, "%.1f", t.g), -1), CL("AOA", S(5, "%.1f°", t.aoa), -1),
                   CL("FUEL KG", S(6, "%.0f", t.fuel), pct(t.fuel, 0, 11000)) };
      c[6].full = 1;
      p_grid(p, c, 7);
    } else {
      p_head(p, d->name, FMT("%s  %s", d->callsign, d->type), VIEW_NAMES[a->view][0], VIEW_NAMES[a->view][1]);
      Cell c[] = { CL("ALT FT", S(0, "%.0f", t.alt), -1), CL("SPD KT", S(1, "%.0f", t.spd), -1),
                   CL("HDG", S(2, "%03.0f°", t.hdg), -1), CL("ROLE", d->role, -1),
                   CL("FUEL %", S(4, "%.0f", t.fuel_pct), t.fuel_pct), CL("LINK %", S(5, "%.0f", t.link), t.link) };
      if (t.fuel_pct < 30) c[4].bar = C_AMBER;
      p_grid(p, c, 6);
    }
    p_note(p, "DEMO DATA — NOT REAL TELEMETRY");
    return;
  }
  if (a->mode == MODE_STATUS) {
    static const char *keys[] = { "s-gen", "s-w", "s-e", "s-r", "s-f" };
    *key = keys[a->comp + 1];
    if (!d) {
      const char *sub = "KAAN-T01  SN 004";
      if (a->comp < 0) {
        p_head(p, "JET STATUS", sub, "SIDE", "/ Y-Z ANGLE");
        Cell c[] = { CL("RPM %", S(0, "%.1f", t.rpm1), pct(t.rpm1, 0, 105)), CL("RPM %", S(1, "%.1f", t.rpm2), pct(t.rpm2, 0, 105)),
                     CL("EGT C", S(2, "%.0f", t.egt1), pct(t.egt1, 0, 960)), CL("EGT C", S(3, "%.0f", t.egt2), pct(t.egt2, 0, 960)),
                     CL("FUEL KG", S(4, "%.0f", t.fuel), pct(t.fuel, 0, 11000)),
                     CL("HYD A", S(5, "%.0f", t.hyd_a), pct(t.hyd_a, 0, 5000)), CL("HYD B", S(6, "%.0f", t.hyd_b), pct(t.hyd_b, 0, 5000)),
                     CL("GUN RD", "180", -1) };
        c[0].top = "ENG 1"; c[1].top = "ENG 2"; c[2].bar = c[3].bar = C_AMBER; c[4].full = 1; c[7].full = 1;
        p_grid(p, c, 8);
        p_slider(p, "SURF", "PITCH", t.pitch, -10, 10);
        p_slider(p, NULL, "ROLL", t.roll, -10, 10);
        return;
      }
      if (a->comp == COMP_WEAPONS) {
        p_head(p, "WEAPONS", sub, "BAY", "/ INTERNAL");
        float x = p->x; p_chip(p, &x, "MASTER ARM SAFE", 0); p_chip(p, &x, "BAY DOOR CLOSED", 0); p->y += 28;
        p_list(p, "BAY L1", "GÖKDOĞAN", "RDY", 0); p_list(p, "BAY L2", "BOZDOĞAN", "RDY", 0);
        p_list(p, "BAY R1", "GÖKDOĞAN", "RDY", 0); p_list(p, "BAY R2", "BOZDOĞAN", "RDY", 0);
        p_list(p, "GUN", "25 MM", "180 RD", 0); p_list(p, "CMS", "CHAFF / FLARE", "60 / 30", 0);
        p->y += 8;
        Cell c[] = { CL("BAY TEMP C", S(0, "%.0f", 18 + t.pitch), 40), CL("LAUNCHER", "OK", 100) };
        p_grid(p, c, 2);
      } else if (a->comp == COMP_ENGINE) {
        p_head(p, "ENGINES", sub, "NOMINAL", "/ BOTH RUNNING");
        Cell c[] = { CL("RPM %", S(0, "%.1f", t.rpm1), pct(t.rpm1, 0, 105)), CL("RPM %", S(1, "%.1f", t.rpm2), pct(t.rpm2, 0, 105)),
                     CL("EGT C", S(2, "%.0f", t.egt1), pct(t.egt1, 0, 960)), CL("EGT C", S(3, "%.0f", t.egt2), pct(t.egt2, 0, 960)),
                     CL("OIL PSI", S(4, "%.0f", t.oil1), pct(t.oil1, 0, 80)), CL("OIL PSI", S(5, "%.0f", t.oil2), pct(t.oil2, 0, 80)),
                     CL("FF KG/H", S(6, "%.0f", t.ff1), pct(t.ff1, 0, 6000)), CL("FF KG/H", S(7, "%.0f", t.ff2), pct(t.ff2, 0, 6000)),
                     CL("VIB IPS", S(8, "%.2f", t.vib1), pct(t.vib1, 0, 1.5f)), CL("VIB IPS", S(9, "%.2f", t.vib2), pct(t.vib2, 0, 1.5f)) };
        c[0].top = "ENG 1"; c[1].top = "ENG 2"; c[2].bar = c[3].bar = C_AMBER;
        p_grid(p, c, 10);
      } else if (a->comp == COMP_RADAR) {
        p_head(p, "AESA RADAR", sub, "RWS", "/ 80 NM");
        Cell c[] = { CL("MODE", "RWS", -1), CL("RANGE", "80 NM", -1), CL("TRACKS", "6", -1), CL("EMCON", "OFF", -1),
                     CL("T/R MOD %", S(4, "%.1f", t.tr_modules), t.tr_modules), CL("COOLANT C", S(5, "%.1f", t.coolant), pct(t.coolant, 0, 60)) };
        p_grid(p, c, 6);
        p_scope(p, a->time);
      } else {
        float tot = t.fuel;
        p_head(p, "FUEL", sub, S(20, "%.0f", tot), "/ KG TOTAL");
        Cell c[] = { CL("FWD", S(0, "%.0f", tot * .22f), pct(tot * .22f, 0, 2400)), CL("AFT", S(1, "%.0f", tot * .26f), pct(tot * .26f, 0, 2400)),
                     CL("L WING", S(2, "%.0f", tot * .17f), pct(tot * .17f, 0, 2400)), CL("R WING", S(3, "%.0f", tot * .17f), pct(tot * .17f, 0, 2400)),
                     CL("FEED", S(4, "%.0f", tot * .18f), pct(tot * .18f, 0, 2400)), CL("FLOW", S(5, "%.0f KG/H", t.ff1 + t.ff2), -1),
                     CL("ENDUR", S(6, "%.0f MIN", floorf(tot / ((t.ff1 + t.ff2) / 60))), -1), CL("BINGO", "2200 KG", -1) };
        c[7].valc = C_AMBER;
        p_grid(p, c, 8);
      }
      p_note(p, "DEMO DATA — NOT REAL TELEMETRY");
      return;
    }
    const char *sub = FMT("%s  %s", d->callsign, d->type);
    static char subb[256]; snprintf(subb, sizeof subb, "%s", sub);
    if (a->comp < 0) {
      p_head(p, "UAV STATUS", subb, "SIDE", "/ Y-Z ANGLE");
      Cell c[] = { CL("RPM %", S(0, "%.1f", t.rpm), pct(t.rpm, 0, 105)), CL("TEMP C", S(1, "%.0f", t.temp), pct(t.temp, 0, 140)),
                   CL("FUEL %", S(2, "%.0f", t.fuel_pct), t.fuel_pct), CL("LINK %", S(3, "%.0f", t.link), t.link),
                   CL("ALT FT", S(4, "%.0f", t.alt), -1), CL("SPD KT", S(5, "%.0f", t.spd), -1) };
      c[0].top = "ENGINE"; c[1].top = " "; c[1].bar = C_AMBER; if (t.fuel_pct < 30) c[2].bar = C_AMBER;
      p_grid(p, c, 6);
      p_slider(p, "SURF", "PITCH", t.pitch, -10, 10);
      p_slider(p, NULL, "ROLL", t.roll, -10, 10);
      return;
    }
    if (a->comp == COMP_WEAPONS) {
      int n = 0; while (n < 4 && d->payload[n]) n++;
      p_head(p, d->payload_label, subb, S(20, "%.0f", n), "/ STATIONS");
      for (int i = 0; i < n; i++) p_list(p, S(21 + (i % 3), "STA %.0f", i + 1), d->payload[i], "RDY", 0);
      p->y += 10; float x = p->x; p_chip(p, &x, "MASTER ARM SAFE", 0); p->y += 26;
    } else if (a->comp == COMP_ENGINE) {
      const char *kind = d->shape.power == POWER_TWIN_PROP ? "TWIN" : d->shape.power == POWER_JET ? "TURBOFAN" : "PUSHER";
      p_head(p, "ENGINE", subb, kind, "/ NOMINAL");
      Cell c[] = { CL("RPM %", S(0, "%.1f", t.rpm), pct(t.rpm, 0, 105)), CL("TEMP C", S(1, "%.0f", t.temp), pct(t.temp, 0, 140)),
                   CL("OIL PSI", S(2, "%.0f", 52 + t.pitch), 65), CL("FF L/H", S(3, "%.0f", d->shape.power == POWER_JET ? 900 + t.roll * 10 : 60 + t.roll), 45) };
      c[1].bar = C_AMBER;
      p_grid(p, c, 4);
    } else if (a->comp == COMP_RADAR) {
      p_head(p, d->sensor_label, subb, "TRACK", "/ GIMBAL");
      Cell c[] = { CL("AZ", S(0, "%.1f°", t.gimbal_az), -1), CL("EL", S(1, "%.1f°", t.gimbal_el), -1), CL("ZOOM", "24x", -1), CL("LASER", "SAFE", -1),
                   CL("HEALTH %", "100", 100), CL("LINK %", S(5, "%.0f", t.link), t.link) };
      p_grid(p, c, 6);
    } else {
      p_head(p, "FUEL", subb, S(20, "%.0f%%", t.fuel_pct), "/ REMAINING");
      Cell c[] = { CL("TOTAL %", S(0, "%.0f", t.fuel_pct), t.fuel_pct), CL("L WING", S(1, "%.0f", t.fuel_pct * .98f), t.fuel_pct * .98f),
                   CL("R WING", S(2, "%.0f", t.fuel_pct * 1.01f), t.fuel_pct * 1.01f), CL("ENDUR", S(3, "%.1f H", t.fuel_pct * .24f), -1),
                   CL("BINGO", "18 %", -1) };
      c[0].full = 1; c[4].valc = C_AMBER;
      p_grid(p, c, 5);
    }
    p_note(p, "DEMO DATA — NOT REAL TELEMETRY");
    return;
  }
  if (a->mode == MODE_WINGMAN) {
    int h = a->hover_hex;
    if (h == -1) {
      *key = "w-kaan";
      Telemetry j; telemetry_jet(a->time, &j);
      p_head(p, "KAAN", "KAAN-T01  5TH GEN FIGHTER", "LEAD", "/ MANNED");
      Cell c[] = { CL("ALT FT", S(0, "%.0f", j.alt), -1), CL("SPD KT", S(1, "%.0f", j.spd), -1), CL("FUEL KG", S(2, "%.0f", j.fuel), pct(j.fuel, 0, 11000)) };
      c[2].full = 1;
      p_grid(p, c, 3);
      p_note(p, a->vehicle == VEH_KAAN ? "ACTIVE AIRCRAFT" : "CLICK TO RETURN CONTROL TO LEAD");
      return;
    }
    if (h >= 0) {
      static char k[16]; snprintf(k, sizeof k, "w-%d", h); *key = k;
      const DroneInfo *x = &DRONES[h];
      Telemetry dt; telemetry_drone(x, h, a->time, &dt);
      static char sub2[96]; snprintf(sub2, sizeof sub2, "%s  %s", x->callsign, x->type);
      static char role[64]; snprintf(role, sizeof role, "/ %s", x->role);
      p_head(p, x->name, sub2, x->status, role);
      Cell c[] = { CL("ALT FT", S(0, "%.0f", dt.alt), -1), CL("SPD KT", S(1, "%.0f", dt.spd), -1),
                   CL("DIST", S(2, "%.1f NM", x->dist), -1), CL("BRG", S(3, "%03.0f°", x->brg), -1),
                   CL("FUEL %", S(4, "%.0f", dt.fuel_pct), dt.fuel_pct), CL("LINK %", S(5, "%.0f", dt.link), dt.link) };
      if (dt.fuel_pct < 30) c[4].bar = C_AMBER;
      p_grid(p, c, 6);
      for (int i = 0; i < 4 && x->payload[i]; i++) p_list(p, S(10 + i, "STA %.0f", i + 1), x->payload[i], "RDY", 0);
      p_note(p, h == a->vehicle ? "ACTIVE — CLICK TO OPEN" : "CLICK TO TAKE CONTROL");
      return;
    }
    *key = "w-list";
    p_head(p, "WINGMEN", "FLIGHT 8 + LEAD", "LINK", "/ MESH");
    for (int i = 0; i < DRONE_COUNT; i++)
      p_list(p, DRONES[i].callsign, DRONES[i].name, i == a->vehicle ? "ACTIVE" : DRONES[i].status, i == a->vehicle || !strcmp(DRONES[i].status, "RTB"));
    p_note(p, "HOVER OR ARROW KEYS FOR DETAILS — CLICK / ENTER TO TAKE CONTROL");
    return;
  }
  /* fleet */
  {
    static char k[16]; snprintf(k, sizeof k, "f-%d", a->fleet_sel); *key = k;
    const FighterInfo *f = &FIGHTERS[a->fleet_sel];
    Telemetry j; telemetry_jet(a->time, &j);
    static char sub3[96]; snprintf(sub3, sizeof sub3, "%s  %s", f->name, f->type);
    static char role[64]; snprintf(role, sizeof role, "/ %s", f->role);
    p_head(p, f->callsign, sub3, f->status, role);
    float dist = sqrtf(f->slot[0] * f->slot[0] + f->slot[2] * f->slot[2]) * 0.006f;
    float brg = fmodf(roundf(atan2f(f->slot[2], f->slot[0]) * 180 / PI_F + 312) + 360, 360);
    int lead = a->fleet_sel == 0;
    Cell c[] = { CL("ALT FT", S(0, "%.0f", f->alt + (j.alt - 28450)), -1), CL("SPD KT", S(1, "%.0f", f->spd + (j.spd - 452)), -1),
                 lead ? CL("POS", "LEAD", -1) : CL("FROM LEAD", S(2, "%.2f NM", dist), -1),
                 lead ? CL("HDG", S(3, "%.0f°", j.hdg), -1) : CL("BRG", S(3, "%03.0f°", brg), -1),
                 CL("FUEL %", S(4, "%.0f", f->fuel), f->fuel) };
    c[4].full = 1;
    p_grid(p, c, 5);
    for (int i = 0; i < 4 && f->loadout[i]; i++) p_list(p, S(10 + i, "STA %.0f", i + 1), f->loadout[i], "RDY", 0);
    p_note(p, "PICK IN THE SCENE OR THE LIST — CONTROL TRANSFER IS IN WINGMAN");
  }
}

static void draw_panel(App *a, float dt) {
  if (is_nose(a)) return;
  const char *key = "";
  Pen dry = { PANEL_X + 20, 0, PANEL_W - 40, 0, 1 };
  panel_content(a, &dry, &key);
  char full[64]; snprintf(full, sizeof full, "%s|%d", key, a->vehicle);
  if (strcmp(full, a->panel_key)) { snprintf(a->panel_key, sizeof a->panel_key, "%s", full); a->panel_age = 0; }
  a->panel_age += dt;
  float k = clampf(a->panel_age / 0.35f, 0, 1);
  float top = 90, h = dry.y + 34;
  ui_rect(PANEL_X, top, PANEL_W, h, C_PANEL);
  ui_rect_stroke(PANEL_X, top, PANEL_W, h, 1, C_LINE);
  Pen p = { PANEL_X + 20, top + 16 + (1 - k) * 4, PANEL_W - 40, 1, k };
  panel_content(a, &p, &key);
}

/* ---------------- menus ---------------- */
static void draw_brackets(float cx, float cy, float w, float h, Col c) {
  float x0 = cx - w / 2, x1 = cx + w / 2, y0 = cy - h / 2, y1 = cy + h / 2;
  const float l[8] = { x0 + 8, y0, x0, y0, x0, y1, x0 + 8, y1 };
  const float r[8] = { x1 - 8, y0, x1, y0, x1, y1, x1 - 8, y1 };
  ui_polyline(l, 4, 3, c, 0);
  ui_polyline(r, 4, 3, c, 0);
}
static void draw_bell_bar(void) {
  enum { N = 120 };
  float pts[2 * N], in[2 * N];
  for (int i = 0; i < N; i++) {
    float t = -1 + 2.f * i / (N - 1);
    pts[2 * i] = W / 2 + t * BAR_A; pts[2 * i + 1] = H - BAR_H * bell(t);
    in[2 * i] = W / 2 + t * (BAR_A - 26); in[2 * i + 1] = H - (BAR_H - 12) * bell(t) + 0.5f;
  }
  ui_fill_to_y(pts, N, H + 1, rgba(0x040c18, 0.68f));
  ui_polyline(pts, N, 7, rgba(0x19b8ff, 0.05f), 0);   /* soft glow under the rim */
  ui_polyline(pts, N, 3, rgba(0x19b8ff, 0.08f), 0);
  ui_polyline(pts, N, 1.3f, C_LINE, 0);
  ui_dashed(in, N, 1, 2, 6, C_LINESOFT, 0);
}
static void draw_side_bell(void) {
  enum { N = 100 };
  float pts[2 * N], in[2 * N];
  for (int i = 0; i < N; i++) {
    float t = -1 + 2.f * i / (N - 1);
    pts[2 * i] = W - SIDE_D * bell(t); pts[2 * i + 1] = SIDE_CY + t * SIDE_A;
    in[2 * i] = W - (SIDE_D - 12) * bell(t) + 0.5f; in[2 * i + 1] = SIDE_CY + t * (SIDE_A - 22);
  }
  ui_fill_to_x(pts, N, W + 1, rgba(0x040c18, 0.66f));
  ui_polyline(pts, N, 7, rgba(0x19b8ff, 0.05f), 0);
  ui_polyline(pts, N, 3, rgba(0x19b8ff, 0.08f), 0);
  ui_polyline(pts, N, 1.3f, C_LINE, 0);
  ui_dashed(in, N, 1, 2, 6, C_LINESOFT, 0);
}
static void draw_menus(App *a) {
  draw_bell_bar();
  for (int i = 0; i < 4; i++) {
    float x, y; main_btn_pos(i, &x, &y);
    int hov = a->hover_btn == HIT_MAIN + i;
    Col c = hov ? rgba(0xffffff, 1) : C_INK;
    if (hov) ui_text_ex(x, y, 21, 0.6f, rgba(0x19b8ff, 0.25f), ALIGN_CENTER, MAIN_LABELS[i]);
    float w = ui_text_ex(x, y, 21, 0.6f, c, ALIGN_CENTER, MAIN_LABELS[i]);
    if (a->mode == i) draw_brackets(x, y - 7, w + 30, 34, rgba(0xffffff, 1));
  }
  if (a->mode == MODE_WINGMAN) return;
  draw_side_bell();
  SideItem it[8]; int n = side_items(a, it);
  int sel = side_selected(a);
  for (int i = 0; i < n; i++) {
    float x, y; side_btn_pos(i, n, &x, &y);
    int hov = a->hover_btn == HIT_SIDE + i;
    float w = ui_text_ex(x, y, 18, 0.5f, hov ? rgba(0xffffff, 1) : C_INK, ALIGN_CENTER, it[i].label);
    if (it[i].sub) ui_text_ex(x, y + 15, 10.5f, 1.0f, C_INK3, ALIGN_CENTER, it[i].sub);
    if (i == sel) draw_brackets(x, y - 6 + (it[i].sub ? 7 : 0), fmaxf(w, it[i].sub ? ui_text_width(10.5f, 1, it[i].sub) : 0) + 26, it[i].sub ? 42 : 30, rgba(0xffffff, 1));
  }
}

/* ---------------- honeycomb ---------------- */
static void draw_hex_cell(float cx, float cy, float r, int state /*0 normal 1 hover 2 active 3 centre*/) {
  float p[12], q[12];
  hex_points(cx, cy, r - 5, p);
  hex_points(cx, cy, r - 12, q);
  Col fill = state == 1 ? rgba(0x1978c8, 0.22f) : state == 2 ? rgba(0xffb02e, 0.12f) : state == 3 ? rgba(0x051020, 0.08f) : rgba(0x051020, 0.6f);
  Col edge = state == 1 ? C_CYAN : state == 2 ? C_AMBER : state == 3 ? rgba(0x8fd3ff, 1) : C_LINE;
  ui_fill_convex(p, 6, fill);
  ui_polyline(p, 6, state == 3 ? 1.6f : 1.3f, edge, 1);
  ui_polyline(q, 6, 1, C_LINESOFT, 1);
}
static void draw_hive(App *a) {
  float cx, cy, r, sh; hive_geom(&cx, &cy, &r, &sh);
  int lead_active = a->vehicle == VEH_KAAN;
  draw_hex_cell(cx, cy, r, a->hover_hex == -1 && !lead_active ? 1 : 3);
  ui_text_ex(cx, cy - r + 22, 10, 1.2f, C_CYAN, ALIGN_CENTER, lead_active ? "ACTIVE" : "LEAD");
  ui_text_ex(cx, cy + r - 12, 14, 0.7f, C_TITLE, ALIGN_CENTER, "KAAN-T01");
  for (int i = 0; i < DRONE_COUNT; i++) {
    float dx, dy; hex_slot(i, r, &dx, &dy);
    float x = cx + dx, y = cy + dy;
    int act = i == a->vehicle, hov = a->hover_hex == i;
    draw_hex_cell(x, y, r, act ? 2 : hov ? 1 : 0);
    float s = r * 1.0f * (hov ? 1.08f : 1);
    ui_image(a->drones[i].icon, x - s / 2, y - s / 2 - r * 0.08f, s, s, rgba(0xffffff, 1));
    int warn = !strcmp(DRONES[i].status, "RTB");
    ui_text_ex(x, y - r * 0.64f, 9.5f, 1.2f, act || warn ? C_AMBER : C_GREEN, ALIGN_CENTER, act ? "ACTIVE" : DRONES[i].status);
    ui_text_ex(x, y + r * 0.62f, 13.5f, 0.7f, C_INK, ALIGN_CENTER, DRONES[i].callsign);
  }
}

static void draw_return(App *a) {
  if (a->vehicle == VEH_KAAN) return;
  float p[12]; hex_points(RET_X, RET_Y, hex_r_for_return(), p);
  int hov = a->hover_btn == HIT_RETURN;
  ui_fill_convex(p, 6, hov ? rgba(0xffb02e, 0.18f) : rgba(0x051020, 0.72f));
  ui_polyline(p, 6, 1.6f, C_AMBER, 1);
  float s = 64;
  ui_image(a->kaan.icon, RET_X - s / 2, RET_Y - s / 2 - 8, s, s, rgba(0xffffff, 1));
  ui_text_ex(RET_X, RET_Y + 36, 12.5f, 1, C_AMBER, ALIGN_CENTER, "KAAN");
}

/* ---------------- status callout ---------------- */
static void draw_callout(App *a) {
  if (a->mode != MODE_STATUS || a->comp < 0 || a->tt < 0.85f) return;
  M4 root = subject_root(a);
  float x, y;
  if (!project(a, m4point(root, subject_model(a)->anchor[a->comp]), &x, &y)) return;
  float lx = fminf(x + 90, W - 380), ly = fmaxf(y - 90, 60);
  ui_circle(x, y, 7, 1.5f, C_AMBER);
  const float pl[6] = { x + 5, y - 5, lx, ly, lx + 170, ly };
  ui_polyline(pl, 3, 1.3f, C_AMBER, 0);
  SideItem it[8]; side_items(a, it);
  ui_text_ex(lx + 4, ly - 8, 16, 0.6f, C_INK, ALIGN_LEFT, it[a->comp].label);
  ui_text_ex(lx + 4, ly + 18, 11.5f, 1.0f, C_AMBER, ALIGN_LEFT, "STATUS: NOMINAL");
}

/* ---------------- fleet marks ---------------- */
static M4 fighter_root(App *a, int i) {
  if (i == 0) return subject_root(a);
  float ph = a->time * 0.5f + a->fighters[i].phase;
  V3 s = a->fighters[i].slot;
  return model_root_matrix(v3(s.x + sinf(ph * 0.7f) * 1.5f, s.y + sinf(ph) * 0.8f, s.z + cosf(ph * 0.6f) * 1.2f),
                           DEG(sinf(ph * 0.8f) * 5), DEG(2 + sinf(ph * 0.5f)));
}
static void compute_fleet_rects(App *a) {
  for (int i = 0; i < FIGHTER_COUNT; i++) {
    const Model *m = a->fighters[i].model;
    M4 root = fighter_root(a, i);
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f; int ok = 1;
    for (int c = 0; c < 8 && ok; c++) {
      V3 p = v3(c & 1 ? m->bmax.x : m->bmin.x, c & 2 ? m->bmax.y : m->bmin.y, c & 4 ? m->bmax.z : m->bmin.z);
      float sx, sy;
      if (!project(a, m4point(root, p), &sx, &sy)) { ok = 0; break; }
      x0 = fminf(x0, sx); y0 = fminf(y0, sy); x1 = fmaxf(x1, sx); y1 = fmaxf(y1, sy);
    }
    a->frect_ok[i] = ok;
    a->frect[i][0] = x0; a->frect[i][1] = y0; a->frect[i][2] = x1; a->frect[i][3] = y1;
  }
}
static void draw_fleet_marks(App *a) {
  for (int i = 0; i < FIGHTER_COUNT; i++) {
    if (!a->frect_ok[i]) continue;
    float *r = a->frect[i];
    float cx = (r[0] + r[2]) / 2, cy = (r[1] + r[3]) / 2;
    if (i == a->fleet_sel) {
      float s = fmaxf(r[2] - r[0], r[3] - r[1]) + 16;
      const float sq[8] = { cx - s / 2, cy - s / 2, cx + s / 2, cy - s / 2, cx + s / 2, cy + s / 2, cx - s / 2, cy + s / 2 };
      ui_dashed(sq, 4, 1.4f, 7, 5, C_CYAN, 1);
      ui_text_ex(cx - s / 2, cy - s / 2 - 8, 14, 0.8f, C_TITLE, ALIGN_LEFT, FIGHTERS[i].callsign);
    } else {
      ui_text_ex(cx, r[1] - 6, 12, 0.7f, C_INK3, ALIGN_CENTER, FIGHTERS[i].callsign);
    }
  }
}

/* ---------------- HUD (F-16 style navigation HUD) ---------------- */
static void hud_line(float x0, float y0, float x1, float y1) {
  ui_line(x0, y0, x1, y1, 3.2f, rgba(0x4dff73, 0.18f));
  ui_line(x0, y0, x1, y1, 1.3f, C_HUD);
}
static void hud_text(float x, float y, float size, int align, const char *s) { ui_text_ex(x, y, size, 0.4f, C_HUD, align, s); }
static void hud_rect(float x, float y, float w, float h) {
  ui_rect(x, y, w, h, rgba(0x020810, 0.55f));
  hud_line(x, y, x + w, y); hud_line(x + w, y, x + w, y + h); hud_line(x + w, y + h, x, y + h); hud_line(x, y + h, x, y);
}
static void draw_hud(App *a) {
  Telemetry t; telemetry_subject(a, &t);
  float cx = W / 2, cy = H / 2;
  V3 cp = a->cam.pos;
  /* pitch ladder + horizon: projections of real directions, so they sit on the visible horizon */
  ui_scissor((int)(cx - W * 0.2f), (int)(H * 0.14f), (int)(W * 0.4f), (int)(H * 0.62f));
  for (int ang = -30; ang <= 30; ang += 5) {
    float r = DEG(ang);
    V3 p0 = v3add(cp, v3scale(v3(cosf(r), sinf(r), 0), 1000));
    float x0, y0, x1, y1;
    if (!project(a, p0, &x0, &y0) || !project(a, v3add(p0, v3(0, 0, 60)), &x1, &y1)) continue;
    float l = sqrtf((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0)); if (l < 1e-3f) continue;
    float ux = (x1 - x0) / l, uy = (y1 - y0) / l, nx = -uy, ny = ux;
    if (ang == 0) {
      hud_line(x0 - ux * W * 0.4f, y0 - uy * W * 0.4f, x0 - ux * 60, y0 - uy * 60);
      hud_line(x0 + ux * 60, y0 + uy * 60, x0 + ux * W * 0.4f, y0 + uy * W * 0.4f);
      continue;
    }
    float tk = ang > 0 ? 9.f : -9.f;
    for (int side = -1; side <= 1; side += 2) {
      float a0 = side * 44.f, a1 = side * 120.f;
      if (ang > 0) hud_line(x0 + ux * a0, y0 + uy * a0, x0 + ux * a1, y0 + uy * a1);
      else for (float d = 0; d < 76; d += 15) {   /* dashed below the horizon */
        float s0 = a0 + side * d, s1 = a0 + side * fminf(d + 9, 76);
        hud_line(x0 + ux * s0, y0 + uy * s0, x0 + ux * s1, y0 + uy * s1);
      }
      float ex = x0 + ux * a1, ey = y0 + uy * a1;
      hud_line(ex, ey, ex + nx * tk, ey + ny * tk);
      char num[8]; snprintf(num, sizeof num, "%d", abs(ang));
      hud_text(x0 + ux * side * 142, y0 + uy * side * 142 + 5, 15, ALIGN_CENTER, num);
    }
  }
  ui_scissor_off();
  /* boresight: where the nose points */
  float bx, by;
  M4 root = subject_root(a);
  if (!project(a, m4point(root, v3add(subject_model(a)->nose, v3(1000, 0, 0))), &bx, &by)) { bx = cx; by = cy; }
  hud_line(bx - 14, by, bx + 14, by); hud_line(bx, by - 14, bx, by + 14);
  /* flight path marker: level flight → velocity along +x */
  float fx, fy;
  if (project(a, v3add(cp, v3(1000, 0, 0)), &fx, &fy)) {
    float c[2 * 24];
    for (int i = 0; i < 24; i++) { float an = i * 2 * PI_F / 24; c[2 * i] = fx + cosf(an) * 7; c[2 * i + 1] = fy + sinf(an) * 7; }
    for (int i = 0; i < 24; i++) hud_line(c[2 * i], c[2 * i + 1], c[2 * ((i + 1) % 24)], c[2 * ((i + 1) % 24) + 1]);
    hud_line(fx - 21, fy, fx - 7, fy); hud_line(fx + 7, fy, fx + 21, fy); hud_line(fx, fy - 7, fx, fy - 16);
  }
  /* airspeed tape (left) */
  float tx = cx - W * 0.21f, ppk = 3.2f;
  hud_line(tx, cy - 170, tx, cy + 170);
  for (int v = (int)ceilf((t.spd - 55) / 10) * 10; v <= t.spd + 55; v += 10) {
    float y = cy + (t.spd - v) * ppk; int big = v % 50 == 0;
    hud_line(tx, y, tx - (big ? 14 : 8), y);
    if (big && fabsf(y - cy) > 26) hud_text(tx - 20, y + 5, 15, ALIGN_RIGHT, FMT("%d", v));
  }
  hud_rect(tx - 78, cy - 14, 62, 28);
  hud_text(tx - 22, cy + 7, 20, ALIGN_RIGHT, FMT("%.0f", t.spd));
  hud_text(tx - 78, cy - 190, 16, ALIGN_LEFT, FMT("%.1f G", t.g));
  hud_text(tx - 78, cy + 210, 16, ALIGN_LEFT, FMT("M %.2f", t.mach));
  hud_text(tx - 78, cy + 232, 16, ALIGN_LEFT, FMT("α %.1f", t.aoa));
  /* altitude tape (right) */
  float ax = cx + W * 0.21f, ppf = 0.32f;
  hud_line(ax, cy - 170, ax, cy + 170);
  for (int v = (int)ceilf((t.alt - 520) / 100) * 100; v <= t.alt + 520; v += 100) {
    float y = cy + (t.alt - v) * ppf; int big = v % 500 == 0;
    hud_line(ax, y, ax + (big ? 14 : 8), y);
    if (big && fabsf(y - cy) > 26) hud_text(ax + 20, y + 5, 15, ALIGN_LEFT, FMT("%d,%03d", v / 1000, v % 1000));
  }
  hud_rect(ax + 16, cy - 14, 86, 28);
  int alt = (int)roundf(t.alt);
  hud_text(ax + 96, cy + 7, 20, ALIGN_RIGHT, FMT("%d,%03d", alt / 1000, alt % 1000));
  hud_text(ax + 16, cy - 190, 16, ALIGN_LEFT, "NAV");
  hud_text(ax + 16, cy + 210, 16, ALIGN_LEFT, "AL 1500");
  hud_text(ax + 16, cy + 232, 16, ALIGN_LEFT, "005 > 12.4");
  /* heading tape (bottom) */
  float hy = H * 0.8f, hw = fminf(W * 0.3f, 460), pxd = hw / 40;
  hud_line(cx, hy - 10, cx - 7, hy - 20); hud_line(cx, hy - 10, cx + 7, hy - 20);
  for (int d = (int)ceilf((t.hdg - 20) / 5) * 5; d <= t.hdg + 20; d += 5) {
    float x = cx + (d - t.hdg) * pxd; int big = d % 10 == 0;
    hud_line(x, hy, x, hy + (big ? 12 : 7));
    if (big) hud_text(x, hy + 30, 15, ALIGN_CENTER, FMT("%02d", ((d % 360 + 360) % 360) / 10));
  }
}

/* ---------------- transfer overlay ---------------- */
static void draw_transfer(App *a) {
  if (a->transfer_t <= 0) return;
  float t = a->transfer_t, k = t < 0.3f ? t / 0.3f : t < 0.95f ? 1 : fmaxf(0, 1 - (t - 0.95f) / 0.3f);
  ui_rect(0, 0, W, H, rgba(0x02060e, 0.9f * k));
  float sy = H / 2 - 26 + sinf(t * 6) * 70;
  for (int i = 0; i < 24; i++) {
    float u = i / 23.f, al = (1 - fabsf(u * 2 - 1)) * k;
    ui_rect(u * W, sy, W / 23 + 1, 2, rgba(0x19b8ff, al));
  }
  const char *cs = a->transfer_to == VEH_KAAN ? "KAAN-T01" : DRONES[a->transfer_to].callsign;
  ui_text_ex(W / 2, H / 2 + 10, 26, 5, col_alpha(C_TITLE, k), ALIGN_CENTER, FMT("LINK TRANSFER  »  %s", cs));
}

/* ======================= frame ======================= */
void app_frame(App *a, float dt) {
  a->frame_ms += (dt * 1000 - a->frame_ms) * 0.1f;
  a->time += dt;
  a->terrain_offset = fmodf(a->terrain_offset + dt * 70, 12800);
  a->prop_angle += dt * 40;
  if (a->transfer_t > 0) {
    a->transfer_t += dt;
    if (!a->transfer_done && a->transfer_t >= 0.65f) { transfer_switch(a); a->transfer_done = 1; }
    if (a->transfer_t > 1.3f) a->transfer_t = 0;
  }
  update_camera(a, dt);

  glViewport(0, 0, APP_W, APP_H);
  glClearColor(0.02f, 0.05f, 0.1f, 1);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  {
    V3 f = v3norm(v3sub(a->cam.look, a->cam.pos)), r = v3norm(v3cross(f, a->cam.up)), u = v3cross(r, f);
    scene_draw_sky(&a->c3, f, r, u, DEG(a->cam.fov), W / H, 2 * a->cam.shift / W);
  }

  const Model *m = subject_model(a);
  M4 root = subject_root(a);
  int xray = a->mode == MODE_STATUS ? a->comp : -1;
  scene_draw_model(&a->c3, m, root, xray, a->time, a->prop_angle);
  if (a->mode == MODE_FLEET)
    for (int i = 1; i < FIGHTER_COUNT; i++) scene_draw_model(&a->c3, a->fighters[i].model, fighter_root(a, i), -1, a->time, a->prop_angle);
  scene_draw_terrain(&a->c3, a->terrain_offset);
  if (xray >= 0) scene_draw_ghosts(&a->c3, m, root);

  if (a->mode == MODE_FLEET) compute_fleet_rects(a);
  ui_begin(APP_W, APP_H);
  if (is_nose(a) && a->tt > 0.6f) draw_hud(a);
  draw_callout(a);
  if (a->mode == MODE_FLEET) draw_fleet_marks(a);
  if (a->mode == MODE_WINGMAN && a->tt > 0.5f) draw_hive(a);
  draw_panel(a, dt);
  draw_menus(a);
  draw_return(a);
  ui_text_ex(20, 30, 17, 0.4f, C_INK, ALIGN_LEFT, FMT("%.6fms", a->frame_ms));
  draw_transfer(a);
  ui_flush();
}

/* ======================= lifecycle ======================= */
/* <asset_dir>/<id>.obj replaces the procedural model when present */
static int try_asset(Model *m, const char *dir, const char *id, float radius) {
  if (!dir) return 0;
  char path[512]; snprintf(path, sizeof path, "%s/%s.obj", dir, id);
  if (model_load_obj(m, path, radius)) return 0;
  fprintf(stderr, "model: %s\n", path);
  return 1;
}

App *app_create(const char *assets) {
  App *a = calloc(1, sizeof *a);
  scene_init();
  ui_init(scene_font_texture());
  if (!try_asset(&a->kaan, assets, "kaan", 11)) model_build_jet(&a->kaan, "TC-KAAN", 11);
  scene_make_icon(&a->kaan);
  for (int i = 0; i < DRONE_COUNT; i++) {
    if (!try_asset(&a->drones[i], assets, DRONES[i].id, 11)) model_build_drone(&a->drones[i], &DRONES[i].shape, 11);
    scene_make_icon(&a->drones[i]);
  }
  for (int i = 0; i < FIGHTER_COUNT; i++) {
    const FighterInfo *f = &FIGHTERS[i];
    a->fighters[i].slot = v3(f->slot[0], f->slot[1], f->slot[2]);
    a->fighters[i].phase = i * 2.3f;
    if (i == 0) { a->fighters[i].model = &a->kaan; continue; }
    float rad = 11 * f->real_length / 21;
    if (try_asset(&a->others[i], assets, f->id, rad)) {}
    else if (f->tail_text) model_build_jet(&a->others[i], f->tail_text, rad);
    else model_build_drone(&a->others[i], &f->shape, rad);
    a->fighters[i].model = &a->others[i];
  }
  a->mode = MODE_OVERVIEW; a->view = VIEW_SIDE; a->comp = -1; a->vehicle = VEH_KAAN;
  a->hover_hex = -2; a->focus_hex = -2; a->tt = 1; a->tdur = 1;
  a->orb_zoom = a->orb_tzoom = 1;
  a->cam = desired_pose(a);
  a->frame_ms = 16;
  return a;
}

int app_quit_requested(App *a) { return a->quit; }

void app_export_models(App *a, const char *dir) {
  char path[512];
  snprintf(path, sizeof path, "%s/kaan.obj", dir); if (!model_export_obj(&a->kaan, path)) printf("%s\n", path);
  for (int i = 0; i < DRONE_COUNT; i++) {
    snprintf(path, sizeof path, "%s/%s.obj", dir, DRONES[i].id);
    if (!model_export_obj(&a->drones[i], path)) printf("%s\n", path);
  }
  for (int i = 1; i < FIGHTER_COUNT; i++) {
    snprintf(path, sizeof path, "%s/%s.obj", dir, FIGHTERS[i].id);
    if (!model_export_obj(&a->others[i], path)) printf("%s\n", path);
  }
}

void app_command(App *a, const char *cmd) {
  char w1[32] = { 0 }, w2[32] = { 0 };
  float f1 = 0, f2 = 0;
  sscanf(cmd, "%31s %31s", w1, w2);
  if (!strcmp(w1, "mode")) {
    const char *names[] = { "overview", "status", "wingman", "fleet" };
    for (int i = 0; i < 4; i++) if (!strcmp(w2, names[i])) set_mode(a, i);
  } else if (!strcmp(w1, "view")) {
    const char *names[] = { "top", "side", "rear", "nose" };
    for (int i = 0; i < 4; i++) if (!strcmp(w2, names[i])) side_click(a, i);
  } else if (!strcmp(w1, "comp")) {
    const char *names[] = { "weapons", "engine", "radar", "fuel" };
    for (int i = 0; i < 4; i++) if (!strcmp(w2, names[i])) side_click(a, i);
  } else if (!strcmp(w1, "control")) {
    if (!strcmp(w2, "kaan")) take_control(a, VEH_KAAN);
    for (int i = 0; i < DRONE_COUNT; i++) if (!strcmp(w2, DRONES[i].id)) take_control(a, i);
  } else if (!strcmp(w1, "hover")) {
    a->hover_hex = -2;
    if (!strcmp(w2, "kaan")) a->hover_hex = -1;
    for (int i = 0; i < DRONE_COUNT; i++) if (!strcmp(w2, DRONES[i].id)) { a->hover_hex = i; a->focus_hex = i; }
  } else if (!strcmp(w1, "fleet")) {
    for (int i = 0; i < FIGHTER_COUNT; i++) if (!strcmp(w2, FIGHTERS[i].id)) a->fleet_sel = i;
  } else if (!strcmp(w1, "orbit") && sscanf(cmd, "%*s %f %f", &f1, &f2) == 2) {
    a->orb_taz += f1; a->orb_tel = clampf(a->orb_tel + f2, DEG(-40), DEG(80));
  } else if (!strcmp(w1, "zoom") && sscanf(cmd, "%*s %f", &f1) == 1) {
    a->orb_tzoom = clampf(a->orb_tzoom * f1, 0.35f, 2.6f);
  } else if (!strcmp(w1, "pointer") && sscanf(cmd, "%*s %f %f", &f1, &f2) == 2) {
    a->px = f1; a->py = f2; update_hover(a, f1, f2);
  } else if (!strcmp(w1, "click") && sscanf(cmd, "%*s %f %f", &f1, &f2) == 2) {
    PlatformEvent e = { EV_POINTER_DOWN, 0, f1, f2, 0, 0 }; app_event(a, &e);
    e.type = EV_POINTER_UP; app_event(a, &e);
  }
}

void app_destroy(App *a) { free(a); }
