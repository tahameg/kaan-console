/* Windowed entry point: platform surface + event loop. F12 saves a screenshot to shots/.
 *   kaan-console [asset-dir]   (default "assets": <id>.obj files there replace procedural models) */
#include "platform.h"
#include "app.h"
#include "png.h"
#include <GLES2/gl2.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
  PlatformConfig cfg = { APP_W, APP_H, "KAAN Flight Console", 4 };
  Platform *p = platform_create(&cfg);
  if (!p) return 1;
  App *app = app_create(argc > 1 ? argv[1] : "assets");   /* optional OBJ overrides */
  double last = platform_time(p);
  int shot = 0;
  for (;;) {
    PlatformEvent ev;
    int want_shot = 0;
    while (platform_poll_event(p, &ev)) {
      if (ev.type == EV_KEY_DOWN && ev.key == KEY_F12) want_shot = 1;
      app_event(app, &ev);
    }
    if (app_quit_requested(app)) break;
    double now = platform_time(p);
    float dt = (float)(now - last);
    last = now;
    app_frame(app, dt > 0.25f ? 0.25f : dt);
    if (want_shot) {
      unsigned char *px = malloc(APP_W * APP_H * 4);
      glReadPixels(0, 0, APP_W, APP_H, GL_RGBA, GL_UNSIGNED_BYTE, px);
      char path[64]; snprintf(path, sizeof path, "shots/shot-%03d.png", shot++);
      if (!png_write_gl(path, APP_W, APP_H, px)) fprintf(stderr, "saved %s\n", path);
      free(px);
    }
    platform_swap(p);
  }
  app_destroy(app);
  platform_destroy(p);
  return 0;
}
