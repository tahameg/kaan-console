/* The flight console app: pure GLES 2.0 + platform events; knows nothing about windows. */
#pragma once
#include "platform.h"

#define APP_W 1600
#define APP_H 900

typedef struct App App;

App *app_create(void);                 /* needs a current ES 2.0 context of APP_W x APP_H */
void app_event(App *a, const PlatformEvent *ev);
void app_frame(App *a, float dt);      /* update + render one frame */
int  app_quit_requested(App *a);
/* scripted control for the screenshot tool, e.g. "mode status", "comp engine", "control akinci",
 * "view nose", "fleet viper1", "hover tb2", "orbit 0.5 -0.2", "zoom 0.6" */
void app_command(App *a, const char *cmd);
void app_destroy(App *a);
