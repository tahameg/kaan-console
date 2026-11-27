/* 3D rendering: sky, scrolling terrain, aircraft (lit / x-ray), top-view icons. */
#pragma once
#include "models.h"

GLuint gl_program(const char *vs, const char *fs);   /* exits on compile errors */

typedef struct {
  M4 view, proj, vp;
  V3 eye;
} Camera3D;

void scene_init(void);
void scene_draw_sky(const Camera3D *cam, V3 fwd, V3 right, V3 up, float fovy, float aspect, float shift_ndc);
void scene_draw_terrain(const Camera3D *cam, float offset);
/* xray_comp: -1 = normal look; otherwise the airframe is ghosted, components shown, that one hot */
void scene_draw_model(const Camera3D *cam, const Model *m, M4 root, int xray_comp, float time, float prop_angle);
void scene_draw_ghosts(const Camera3D *cam, const Model *m, M4 root);  /* additive pass, after opaques */
/* renders a white top view, edge-detects it on the CPU, stores m->icon */
void scene_make_icon(Model *m);
GLuint scene_font_texture(void);
