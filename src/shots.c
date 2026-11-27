/* Headless screenshot tool: drives the app with scripted commands on an off-screen EGL surface.
 *   kaan-shots <out-dir>                      built-in tour of every screen
 *   kaan-shots <out-dir> "<name>|<cmd>@<sec>;..." ...   custom steps, then save <name>.png
 *   kaan-shots --assets <dir> ...             load <id>.obj overrides from dir
 *   kaan-shots --export-obj <dir>             write every procedural model as OBJ */
#include "platform.h"
#include "app.h"
#include "png.h"
#include <GLES2/gl2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *TOUR[] = {
  "overview-side|-@2.5", "overview-top|view top@2.5", "overview-rear|view rear@2.5", "overview-hud|view nose@3",
  "overview-orbit|view side@2;orbit 0.9 0.25@1.5;zoom 0.75@1",
  "status|mode status@2.5", "status-weapons|comp weapons@2.5", "status-engine|comp engine@2.5",
  "status-radar|comp radar@2.5", "status-fuel|comp fuel@2.5", "status-orbit|orbit -1.0 0.2@1.5",
  "wingman|mode wingman@2.5", "wingman-hover|hover akinci@1", "drone-overview|control akinci@3",
  "drone-status-engine|mode status@1.5;comp engine@2.5", "drone-hud|mode overview@1.5;view nose@3",
  "wingman-active|mode wingman@2.5", "back-to-kaan|control kaan@3",
  "fleet|mode fleet@3", "fleet-viper|fleet viper1@0.5", "fleet-orbit|orbit 0.8 0.15@1;zoom 0.6@1.5",
};

static void advance(App *app, float sec) { for (float t = 0; t < sec; t += 1 / 60.f) app_frame(app, 1 / 60.f); }

static void save(const char *dir, const char *name) {
  unsigned char *px = malloc(APP_W * APP_H * 4);
  glReadPixels(0, 0, APP_W, APP_H, GL_RGBA, GL_UNSIGNED_BYTE, px);
  char path[1024]; snprintf(path, sizeof path, "%s/%s.png", dir, name);
  if (!png_write_gl(path, APP_W, APP_H, px)) printf("%s\n", path);
  free(px);
}

/* "name|cmd1@sec;cmd2@sec" */
static void run(App *app, const char *dir, const char *spec) {
  char buf[512]; snprintf(buf, sizeof buf, "%s", spec);
  char *bar = strchr(buf, '|');
  const char *name = buf; char *steps = bar ? bar + 1 : buf;
  if (bar) *bar = 0;
  for (char *s = strtok(steps, ";"); s; s = strtok(NULL, ";")) {
    char *at = strrchr(s, '@'); float sec = 1;
    if (at) { *at = 0; sec = (float)atof(at + 1); }
    if (strcmp(s, "-")) app_command(app, s);
    advance(app, sec);
  }
  save(dir, name);
}

int main(int argc, char **argv) {
  const char *assets = NULL, *export_dir = NULL;
  int ai = 1;
  while (ai + 1 < argc && argv[ai][0] == '-' && argv[ai][1] == '-') {
    if (!strcmp(argv[ai], "--assets")) assets = argv[ai + 1];
    else if (!strcmp(argv[ai], "--export-obj")) export_dir = argv[ai + 1];
    ai += 2;
  }
  const char *dir = ai < argc ? argv[ai++] : "shots";
  PlatformConfig cfg = { APP_W, APP_H, "shots", 4 };
  Platform *p = platform_create(&cfg);
  if (!p) return 1;
  App *app = app_create(assets);
  if (export_dir) { app_export_models(app, export_dir); app_destroy(app); platform_destroy(p); return 0; }
  if (ai < argc) for (int i = ai; i < argc; i++) run(app, dir, argv[i]);
  else for (size_t i = 0; i < sizeof TOUR / sizeof *TOUR; i++) run(app, dir, TOUR[i]);
  app_destroy(app);
  platform_destroy(p);
  return 0;
}
