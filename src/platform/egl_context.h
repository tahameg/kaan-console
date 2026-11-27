/* Shared EGL glue: every backend hands in its native display / window and gets an ES 2.0 context. */
#pragma once
#include <EGL/egl.h>

typedef struct {
  EGLDisplay display;
  EGLConfig config;
  EGLContext context;
  EGLSurface surface;
} EglContext;

/* native_window == 0 → pbuffer surface of width x height (off-screen). Returns 0 on success. */
int  egl_context_create(EglContext *c, EGLDisplay display, EGLNativeWindowType native_window,
                        int width, int height, int samples);
void egl_context_destroy(EglContext *c);
