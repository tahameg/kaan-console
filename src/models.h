/* Procedural aircraft: the lead jet, the wingman drones and the other fighters. */
#pragma once
#include "mathx.h"
#include <GLES2/gl2.h>

typedef enum { MAT_SKIN, MAT_SKIN_DARK, MAT_DARK, MAT_GLASS, MAT_GLOW, MAT_PROP, MAT_FLAG, MAT_TEXT, MAT_COUNT } MatId;
/* groups: what the x-ray view hides / shows */
typedef enum { GRP_BODY, GRP_DECAL, GRP_PROP, GRP_WEAPONS, GRP_ENGINE, GRP_RADAR, GRP_FUEL, GRP_COUNT } GroupId;
enum { COMP_WEAPONS = 0, COMP_ENGINE, COMP_RADAR, COMP_FUEL, COMP_COUNT };

typedef struct {
  GLuint vbo, ibo;
  int count;
  MatId mat;
  GroupId grp;
  int spin;      /* propeller: rotates about x through pivot */
  V3 pivot;
  float *cpu_v;  /* CPU copy (6 floats / vertex) kept for OBJ export */
  unsigned short *cpu_i;
  int cpu_nv;
} Part;

typedef struct {
  Part parts[48];
  int nparts;
  /* normalisation: root space = (model space - center) * scale */
  V3 center;
  float scale, radius;
  V3 bmin, bmax;          /* bounds in root space */
  V3 nose;                /* nose tip, root space */
  V3 anchor[COMP_COUNT];  /* component centres, root space */
  float anchor_r[COMP_COUNT];
  float top_extent;
  GLuint icon;            /* top-view silhouette texture (RGBA) */
} Model;

typedef enum { BODY_MALE, BODY_JET, BODY_WING } BodyKind;
typedef enum { TAIL_NONE, TAIL_V, TAIL_INV_V, TAIL_TWIN, TAIL_CONV, TAIL_T } TailKind;
typedef enum { POWER_PUSHER, POWER_TWIN_PROP, POWER_JET } PowerKind;

typedef struct {
  BodyKind body; float length, radius; PowerKind power; TailKind tail;
  int canard, internal_bay, top_intake, hardpoints, chin_intake;
  float tail_chord, tail_span;      /* 0 = default */
  float canopy_at, canopy_len;      /* 0 = no canopy */
  struct { float x, root, tip, span, sweep, y, thick, dihedral; } wing;
} DroneShape;

void model_build_jet(Model *m, const char *tail_text, float target_radius);
void model_build_drone(Model *m, const DroneShape *s, float target_radius);
/* Load a mesh from OBJ instead of the procedural build. Object / group / material names pick the
 * part: "weapons", "engine", "radar", "fuel", "prop", "decal" (else body) and "glass", "dark",
 * "skin_dark", "glow", "prop" (else skin) — e.g. "o radar", "g body.glass". 0 = ok. */
int  model_load_obj(Model *m, const char *path, float target_radius);
/* Write a model's parts as OBJ with those names (decal text/flag quads are skipped). 0 = ok. */
int  model_export_obj(const Model *m, const char *path);
/* root-space → world: position + attitude (roll about x, pitch about z) */
M4 model_root_matrix(V3 pos, float roll, float pitch);
/* model (mesh) space → root space */
M4 model_norm_matrix(const Model *m);
