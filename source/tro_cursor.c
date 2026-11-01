/* tro_cursor.c -- the menus' pointer, drawn over the finished frame.
 *
 * The game's menus are made for a finger and have no selection to move with
 * a D-pad, so outside a run the controller moves a pointer and A touches the
 * screen under it (dcr_input.c), as deadspace_nx does. deadspace_nx draws
 * its pointer with the runtime's overlay (gl_blit.c), which is GLES 1's
 * fixed pipeline; Unity's context is GLES 3, so this one is its own: a quad
 * of four vertices made in the vertex shader (no arrays, an empty vertex
 * array object bound) and a ring worked out per pixel -- a white dot in a
 * white ring, each with a dark rim, readable on any background. Every GL
 * state it sets is read first and put back, since Unity keeps a copy of its
 * state and skips calls it believes made. On the engine's render thread,
 * just before the swap (tro_gl.c). MIT.
 */
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <stdint.h>

#include "tro_view.h"
#include "util.h"

#define RADIUS 15.0f /* pixels at 720p */
#define VERTEX_ARRAY_BINDING 0x85B5
#define DRAW_FRAMEBUFFER 0x8CA9

static volatile int g_show;
static volatile float g_x, g_y; /* in the game's picture, from its top left */

void tro_cursor_set(int show, float x, float y) {
  g_x = x;
  g_y = y;
  g_show = show;
}

static const char k_vs[] = "#version 300 es\n"
                           "uniform vec4 u_rect;\n" /* x0 y0 x1 y1, clip space */
                           "void main() {\n"
                           "  gl_Position = vec4((gl_VertexID & 1) == 0 ? u_rect.x : u_rect.z,\n"
                           "                     gl_VertexID < 2 ? u_rect.y : u_rect.w, 0.0, 1.0);\n"
                           "}\n";
static const char k_fs[] = "#version 300 es\n"
                           "precision mediump float;\n"
                           "uniform vec3 u_c;\n" /* centre (window pixels, bottom left), radius */
                           "out vec4 o;\n"
                           "float band(float d, float a, float b) { return smoothstep(a - 1.0, a, d) * (1.0 - smoothstep(b, b + 1.0, d)); }\n"
                           "void main() {\n"
                           "  float d = length(gl_FragCoord.xy - u_c.xy) / u_c.z * 15.0;\n"
                           "  float white = band(d, -2.0, 3.5) + band(d, 9.0, 12.0);\n"
                           "  float dark = band(d, -2.0, 5.5) + band(d, 7.0, 14.0);\n"
                           "  float a = max(white, dark * 0.6);\n"
                           "  if (a <= 0.0) discard;\n"
                           "  o = vec4(vec3(white > 0.5 ? 1.0 : 0.0), a);\n"
                           "}\n";

static GLuint g_prog, g_vao;
static GLint g_u_rect, g_u_c;
static int g_ready; /* 0 not tried, 1 ready, -1 failed */
static void (*gen_vertex_arrays)(GLsizei, GLuint *);
static void (*bind_vertex_array)(GLuint);

static GLuint shader(GLenum type, const char *src) {
  GLuint s = glCreateShader(type);
  glShaderSource(s, 1, &src, NULL);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[256] = "";
    glGetShaderInfoLog(s, sizeof log, NULL, log);
    debugPrintf("[cursor] shader: %s\n", log);
  }
  return s;
}

static int setup(void) {
  if (g_ready)
    return g_ready > 0;
  g_ready = -1;
  gen_vertex_arrays = (void (*)(GLsizei, GLuint *))eglGetProcAddress("glGenVertexArrays");
  bind_vertex_array = (void (*)(GLuint))eglGetProcAddress("glBindVertexArray");
  if (!gen_vertex_arrays || !bind_vertex_array)
    return 0;
  GLuint vs = shader(GL_VERTEX_SHADER, k_vs), fs = shader(GL_FRAGMENT_SHADER, k_fs);
  g_prog = glCreateProgram();
  glAttachShader(g_prog, vs);
  glAttachShader(g_prog, fs);
  glLinkProgram(g_prog);
  glDeleteShader(vs);
  glDeleteShader(fs);
  GLint ok = 0;
  glGetProgramiv(g_prog, GL_LINK_STATUS, &ok);
  if (!ok) {
    debugPrintf("[cursor] the pointer's program did not link: no pointer\n");
    return 0;
  }
  g_u_rect = glGetUniformLocation(g_prog, "u_rect");
  g_u_c = glGetUniformLocation(g_prog, "u_c");
  gen_vertex_arrays(1, &g_vao);
  g_ready = 1;
  debugPrintf("[cursor] the menus' pointer is ready\n");
  return 1;
}

void tro_cursor_draw(void) {
  if (!g_show || !setup())
    return;
  int sw, sh;
  tro_screen_size(&sw, &sh);
  const float r = RADIUS * (float)sh / 720.0f, cx = (float)tro_view_x() + g_x, cy = (float)sh - g_y;

  /* ---- save ---- */
  GLint prog, vao, draw, vp[4], src_rgb, dst_rgb, src_a, dst_a, eq_rgb, eq_a;
  GLboolean blend, depth, cull, scissor, stencil, mask[4];
  glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
  glGetIntegerv(VERTEX_ARRAY_BINDING, &vao);
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &draw);
  glGetIntegerv(GL_VIEWPORT, vp);
  glGetIntegerv(GL_BLEND_SRC_RGB, &src_rgb);
  glGetIntegerv(GL_BLEND_DST_RGB, &dst_rgb);
  glGetIntegerv(GL_BLEND_SRC_ALPHA, &src_a);
  glGetIntegerv(GL_BLEND_DST_ALPHA, &dst_a);
  glGetIntegerv(GL_BLEND_EQUATION_RGB, &eq_rgb);
  glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &eq_a);
  glGetBooleanv(GL_COLOR_WRITEMASK, mask);
  blend = glIsEnabled(GL_BLEND);
  depth = glIsEnabled(GL_DEPTH_TEST);
  cull = glIsEnabled(GL_CULL_FACE);
  scissor = glIsEnabled(GL_SCISSOR_TEST);
  stencil = glIsEnabled(GL_STENCIL_TEST);

  /* ---- draw ---- */
  if (draw)
    glBindFramebuffer(DRAW_FRAMEBUFFER, 0);
  glViewport(0, 0, sw, sh);
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_STENCIL_TEST);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glUseProgram(g_prog);
  bind_vertex_array(g_vao);
  const float x0 = (cx - r - 2.0f) / (float)sw * 2.0f - 1.0f, x1 = (cx + r + 2.0f) / (float)sw * 2.0f - 1.0f;
  const float y0 = (cy - r - 2.0f) / (float)sh * 2.0f - 1.0f, y1 = (cy + r + 2.0f) / (float)sh * 2.0f - 1.0f;
  glUniform4f(g_u_rect, x0, y0, x1, y1);
  glUniform3f(g_u_c, cx, cy, r);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

  /* ---- restore ---- */
  bind_vertex_array((GLuint)vao);
  glUseProgram((GLuint)prog);
  glColorMask(mask[0], mask[1], mask[2], mask[3]);
  if (stencil) glEnable(GL_STENCIL_TEST);
  if (scissor) glEnable(GL_SCISSOR_TEST);
  if (cull) glEnable(GL_CULL_FACE);
  if (depth) glEnable(GL_DEPTH_TEST);
  glBlendEquationSeparate((GLenum)eq_rgb, (GLenum)eq_a);
  glBlendFuncSeparate((GLenum)src_rgb, (GLenum)dst_rgb, (GLenum)src_a, (GLenum)dst_a);
  if (!blend) glDisable(GL_BLEND);
  glViewport(vp[0], vp[1], vp[2], vp[3]);
  if (draw)
    glBindFramebuffer(DRAW_FRAMEBUFFER, (GLuint)draw);
}
