/* platform.h — the only interface between the app and the OS.
 *
 * A backend creates a native drawing surface, binds an OpenGL ES 2.0 context to it through EGL
 * (see src/platform/egl_context.h, shared by all backends), and turns native input into
 * PlatformEvents. The app never sees X11, Wayland, Android, DRM... types.
 *
 * Backends in this repo:
 *   src/platform/platform_x11.c       desktop window (Xlib + EGL)
 *   src/platform/platform_headless.c  off-screen EGL pbuffer (screenshots, CI)
 * A new platform = one new file implementing the functions below (reuse egl_context.c). */
#pragma once

typedef enum {
  EV_NONE = 0,
  EV_QUIT,
  EV_POINTER_DOWN,   /* x, y, pointer (0 = mouse / first touch) */
  EV_POINTER_UP,
  EV_POINTER_MOVE,
  EV_WHEEL,          /* x, y, wheel (+ = zoom out) */
  EV_KEY_DOWN        /* key */
} EventType;

typedef enum {
  KEY_UNKNOWN = 0, KEY_1, KEY_2, KEY_3, KEY_4, KEY_ESCAPE,
  KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN, KEY_ENTER, KEY_TAB, KEY_F12
} Key;

typedef struct {
  EventType type;
  int pointer;
  float x, y;     /* surface pixels, origin top-left */
  float wheel;
  Key key;
} PlatformEvent;

typedef struct {
  int width, height;   /* fixed surface size */
  const char *title;
  int samples;         /* MSAA samples wanted (0 = none) */
} PlatformConfig;

typedef struct Platform Platform;

Platform *platform_create(const PlatformConfig *cfg);  /* NULL on failure; context is current */
int       platform_poll_event(Platform *p, PlatformEvent *ev); /* 1 = got an event */
void      platform_swap(Platform *p);
double    platform_time(Platform *p);   /* seconds, monotonic */
void      platform_destroy(Platform *p);
