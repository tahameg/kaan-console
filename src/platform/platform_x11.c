/* Desktop backend: a fixed-size Xlib window with an EGL ES 2.0 surface. */
#include "platform.h"
#include "egl_context.h"
#include "posix_time.h"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

struct Platform {
  Display *dpy;
  Window win;
  Atom wm_delete;
  EglContext egl;
  double t0;
  int pending_quit;
};

Platform *platform_create(const PlatformConfig *cfg) {
  Platform *p = calloc(1, sizeof *p);
  p->dpy = XOpenDisplay(NULL);
  if (!p->dpy) { fprintf(stderr, "x11: cannot open display\n"); free(p); return NULL; }
  int scr = DefaultScreen(p->dpy);
  XSetWindowAttributes swa = { 0 };
  swa.event_mask = ExposureMask | KeyPressMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask | StructureNotifyMask;
  swa.background_pixel = BlackPixel(p->dpy, scr);
  p->win = XCreateWindow(p->dpy, RootWindow(p->dpy, scr), 0, 0, cfg->width, cfg->height, 0, CopyFromParent,
                         InputOutput, CopyFromParent, CWEventMask | CWBackPixel, &swa);
  XSizeHints *hints = XAllocSizeHints(); /* fixed size: one resolution only */
  hints->flags = PMinSize | PMaxSize;
  hints->min_width = hints->max_width = cfg->width;
  hints->min_height = hints->max_height = cfg->height;
  XSetWMNormalHints(p->dpy, p->win, hints);
  XFree(hints);
  XStoreName(p->dpy, p->win, cfg->title ? cfg->title : "app");
  p->wm_delete = XInternAtom(p->dpy, "WM_DELETE_WINDOW", False);
  XSetWMProtocols(p->dpy, p->win, &p->wm_delete, 1);
  XMapWindow(p->dpy, p->win);
  XFlush(p->dpy);
  if (egl_context_create(&p->egl, eglGetDisplay((EGLNativeDisplayType)p->dpy), (EGLNativeWindowType)p->win,
                         cfg->width, cfg->height, cfg->samples)) { platform_destroy(p); return NULL; }
  p->t0 = posix_now();
  return p;
}

static Key map_key(KeySym k) {
  switch (k) {
    case XK_1: return KEY_1; case XK_2: return KEY_2; case XK_3: return KEY_3; case XK_4: return KEY_4;
    case XK_Escape: return KEY_ESCAPE; case XK_Left: return KEY_LEFT; case XK_Right: return KEY_RIGHT;
    case XK_Up: return KEY_UP; case XK_Down: return KEY_DOWN; case XK_Return: return KEY_ENTER;
    case XK_Tab: return KEY_TAB; case XK_F12: return KEY_F12;
    default: return KEY_UNKNOWN;
  }
}

int platform_poll_event(Platform *p, PlatformEvent *ev) {
  memset(ev, 0, sizeof *ev);
  while (XPending(p->dpy)) {
    XEvent e;
    XNextEvent(p->dpy, &e);
    switch (e.type) {
      case ClientMessage:
        if ((Atom)e.xclient.data.l[0] == p->wm_delete) { ev->type = EV_QUIT; return 1; }
        break;
      case KeyPress:
        ev->type = EV_KEY_DOWN; ev->key = map_key(XLookupKeysym(&e.xkey, 0));
        if (ev->key) return 1;
        break;
      case ButtonPress:
      case ButtonRelease:
        ev->x = e.xbutton.x; ev->y = e.xbutton.y;
        if (e.xbutton.button == Button4 || e.xbutton.button == Button5) {
          if (e.type == ButtonRelease) break;
          ev->type = EV_WHEEL; ev->wheel = e.xbutton.button == Button4 ? -1.f : 1.f;
          return 1;
        }
        if (e.xbutton.button != Button1) break;
        ev->type = e.type == ButtonPress ? EV_POINTER_DOWN : EV_POINTER_UP;
        return 1;
      case MotionNotify:
        ev->type = EV_POINTER_MOVE; ev->x = e.xmotion.x; ev->y = e.xmotion.y;
        return 1;
      default: break;
    }
  }
  return 0;
}

void platform_swap(Platform *p) { eglSwapBuffers(p->egl.display, p->egl.surface); }
double platform_time(Platform *p) { return posix_now() - p->t0; }

void platform_destroy(Platform *p) {
  if (!p) return;
  egl_context_destroy(&p->egl);
  if (p->win) XDestroyWindow(p->dpy, p->win);
  if (p->dpy) XCloseDisplay(p->dpy);
  free(p);
}
