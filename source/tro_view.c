/* tro_view.c -- the game's picture in portrait, centred on the landscape
 * screen.
 *
 * Temple Run: Oz's menus are laid out for a phone held upright: on a 16:9
 * landscape screen they work, but panels meant to wait off-screen (the
 * results screen's objectives, which slide in with its arrow) show at the
 * sides (hardware 2026-11-01). So the game is told its window is the width
 * of a portrait phone at the screen's full height -- ANativeWindow, EGL,
 * DisplayMetrics, Display and View all say so -- and draws into the left
 * part of the real, landscape framebuffer. tro_gl.c moves that drawing to
 * the middle (glViewport, glScissor, glBlitFramebuffer and the reads, on the
 * default framebuffer only) and paints the bars at the sides black before
 * each frame is shown. Touches are mapped back into the picture
 * (dcr_input.c). The real window, the swap chain and the scaling to the TV
 * stay the runtime's.
 *
 * [display] aspect: 9:16 (a phone, as the game was made for; the default),
 * 3:4 (a tablet's: a bigger picture) or 16:9 (the whole screen, as the first
 * builds had it). MIT.
 */
#include <EGL/egl.h>
#include <stdint.h>
#include <string.h>

#include "dcr_config.h"
#include "imports.h"
#include "tro_view.h"
#include "util.h"

void dcr_window_size(int *w, int *h); /* android_ndk.c: the real window */

static int g_init, g_sw, g_sh, g_vw, g_ox;

static void init(void) {
  if (g_init)
    return;
  g_init = 1;
  dcr_window_size(&g_sw, &g_sh);
  static const int num[] = {9, 3, 16}, den[] = {16, 4, 9};
  int a = dcr_config()->aspect;
  if (a < 0 || a > 2)
    a = 0;
  g_vw = g_sh * num[a] / den[a];
  if (g_vw > g_sw || g_vw <= 0)
    g_vw = g_sw;
  g_vw &= ~1;
  g_ox = (g_sw - g_vw) / 2;
  debugPrintf("[view] the game draws %dx%d, centred at x %d of the %dx%d screen (aspect %s)\n", g_vw, g_sh, g_ox, g_sw,
              g_sh, a == 0 ? "9:16" : a == 1 ? "3:4" : "16:9");
}

void tro_view_size(int *w, int *h) {
  init();
  if (w)
    *w = g_vw;
  if (h)
    *h = g_sh;
}

int tro_view_x(void) {
  init();
  return g_ox;
}

void tro_screen_size(int *w, int *h) {
  init();
  if (w)
    *w = g_sw;
  if (h)
    *h = g_sh;
}

/* ------------------------------------------------- what the engine is told */
int32_t b_ANativeWindow_setBuffersGeometry(void *w, int32_t width, int32_t height, int32_t fmt); /* android_ndk.c */
EGLBoolean b_eglQuerySurface(EGLDisplay d, EGLSurface s, EGLint a, EGLint *v);                    /* gl_mesa.c */

static int32_t v_getWidth(void *w) {
  int vw;
  tro_view_size(&vw, NULL);
  return vw;
}

static int32_t v_getHeight(void *w) {
  int vh;
  tro_view_size(NULL, &vh);
  return vh;
}

/* A size asked for that is the picture's means the window as it is: the
 * real buffers stay screen-sized (a portrait buffer would be stretched
 * across the TV). */
static int32_t v_setBuffersGeometry(void *w, int32_t width, int32_t height, int32_t fmt) {
  int vw, vh;
  tro_view_size(&vw, &vh);
  if (width == vw && height == vh)
    width = height = 0;
  return b_ANativeWindow_setBuffersGeometry(w, width, height, fmt);
}

/* The window surface's width is the picture's (a pbuffer's is its own). */
static EGLBoolean v_eglQuerySurface(EGLDisplay d, EGLSurface s, EGLint a, EGLint *v) {
  EGLBoolean r = b_eglQuerySurface(d, s, a, v);
  int sw;
  tro_screen_size(&sw, NULL);
  if (r && v && a == EGL_WIDTH && *v == sw)
    *v = (EGLint)v_getWidth(NULL);
  return r;
}

const DynLibFunction port_imports[] = {
    {"ANativeWindow_getWidth", (uintptr_t)v_getWidth},
    {"ANativeWindow_getHeight", (uintptr_t)v_getHeight},
    {"ANativeWindow_setBuffersGeometry", (uintptr_t)v_setBuffersGeometry},
    {"eglQuerySurface", (uintptr_t)v_eglQuerySurface},
};
const int port_imports_count = sizeof port_imports / sizeof port_imports[0];
