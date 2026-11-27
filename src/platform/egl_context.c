#include "egl_context.h"
#include <stdio.h>

static int pick_config(EglContext *c, EGLint surface_bit, int samples) {
  for (int s = samples; s >= 0; s = s ? s / 2 : -1) {
    const EGLint attrs[] = {
      EGL_SURFACE_TYPE, surface_bit, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
      EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24,
      EGL_SAMPLE_BUFFERS, s ? 1 : 0, EGL_SAMPLES, s, EGL_NONE };
    EGLint n = 0;
    if (eglChooseConfig(c->display, attrs, &c->config, 1, &n) && n > 0) return s;
    if (s == 0) break;
  }
  return -1;
}

int egl_context_create(EglContext *c, EGLDisplay display, EGLNativeWindowType win, int w, int h, int samples) {
  c->display = display;
  if (c->display == EGL_NO_DISPLAY || !eglInitialize(c->display, NULL, NULL)) { fprintf(stderr, "egl: no display\n"); return 1; }
  eglBindAPI(EGL_OPENGL_ES_API);
  int got = pick_config(c, win ? EGL_WINDOW_BIT : EGL_PBUFFER_BIT, samples);
  if (got < 0) { fprintf(stderr, "egl: no ES2 config\n"); return 1; }
  if (win) {
    c->surface = eglCreateWindowSurface(c->display, c->config, win, NULL);
  } else {
    const EGLint pb[] = { EGL_WIDTH, w, EGL_HEIGHT, h, EGL_NONE };
    c->surface = eglCreatePbufferSurface(c->display, c->config, pb);
  }
  if (c->surface == EGL_NO_SURFACE) { fprintf(stderr, "egl: surface failed (0x%x)\n", eglGetError()); return 1; }
  const EGLint ctx[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
  c->context = eglCreateContext(c->display, c->config, EGL_NO_CONTEXT, ctx);
  if (c->context == EGL_NO_CONTEXT) { fprintf(stderr, "egl: context failed\n"); return 1; }
  eglMakeCurrent(c->display, c->surface, c->surface, c->context);
  eglSwapInterval(c->display, 1);
  fprintf(stderr, "egl: ES2 context, %dx MSAA, %s surface\n", got, win ? "window" : "pbuffer");
  return 0;
}

void egl_context_destroy(EglContext *c) {
  if (c->display == EGL_NO_DISPLAY) return;
  eglMakeCurrent(c->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  if (c->context != EGL_NO_CONTEXT) eglDestroyContext(c->display, c->context);
  if (c->surface != EGL_NO_SURFACE) eglDestroySurface(c->display, c->surface);
  eglTerminate(c->display);
}
