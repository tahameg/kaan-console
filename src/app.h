/* The flight console app: pure GLES 2.0 + platform events; knows nothing about windows. */
#pragma once
#include "platform.h"

#define APP_W 1600
#define APP_H 900

typedef struct App App;

/* needs a current ES 2.0 context of APP_W x APP_H. asset_dir (may be NULL): <id>.obj files there
 * replace the procedural models (ids: kaan, kizilelma, anka3, akinci, tb3, tb2, aksungur, anka,
 * simsek, kaan2, viper1, viper2, hurjet) */
App *app_create(const char *asset_dir);
/* writes every procedural model as <dir>/<id>.obj (a starting point for real assets) */
void app_export_models(App *a, const char *dir);
void app_event(App *a, const PlatformEvent *ev);
void app_frame(App *a, float dt);      /* update + render one frame */
int  app_quit_requested(App *a);
/* scripted control for the screenshot tool, e.g. "mode status", "comp engine", "control akinci",
 * "view nose", "fleet viper1", "hover tb2", "orbit 0.5 -0.2", "zoom 0.6" */
void app_command(App *a, const char *cmd);
void app_destroy(App *a);
