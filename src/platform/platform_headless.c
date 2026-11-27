/* Off-screen backend: an EGL pbuffer, no window, no input. Used by the screenshot tool and CI.
 * Prefers Mesa's surfaceless platform so it also runs without a display server. */
#include "platform.h"
#include "egl_context.h"
#include "posix_time.h"
#include <EGL/eglext.h>
#include <stdlib.h>
#include <stdio.h>

struct Platform { EglContext egl; double t0; };

Platform *platform_create(const PlatformConfig *cfg) {
  Platform *p = calloc(1, sizeof *p);
  EGLDisplay d = EGL_NO_DISPLAY;
  PFNEGLGETPLATFORMDISPLAYEXTPROC get = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
#ifdef EGL_PLATFORM_SURFACELESS_MESA
  if (get) d = get(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
#endif
  if (d == EGL_NO_DISPLAY || egl_context_create(&p->egl, d, 0, cfg->width, cfg->height, cfg->samples)) {
    if (d != EGL_NO_DISPLAY) egl_context_destroy(&p->egl);
    if (egl_context_create(&p->egl, eglGetDisplay(EGL_DEFAULT_DISPLAY), 0, cfg->width, cfg->height, cfg->samples)) {
      free(p); return NULL;
    }
  }
  p->t0 = posix_now();
  return p;
}
int platform_poll_event(Platform *p, PlatformEvent *ev) { (void)p; (void)ev; return 0; }
void platform_swap(Platform *p) { (void)p; }
double platform_time(Platform *p) { return posix_now() - p->t0; }
void platform_destroy(Platform *p) { if (p) { egl_context_destroy(&p->egl); free(p); } }
