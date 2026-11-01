/* tro_gl.c -- the game's GL, adjusted for Mesa and for the centred portrait
 * picture (the runtime's GL layer calls port_gl_wrap for every gl* the
 * engine looks up, and port_gl_before_swap before each frame is shown).
 *
 * SHADOW LOOKUPS. Unity 5.3's shadow shaders are ESSL 1.00 with
 * GL_EXT_shadow_samplers enabled, and Mesa 20.1 here rejects them: "no
 * function with name 'shadow2DProjEXT'", then the cascade of mix()/clamp()
 * errors on its result (hardware 2026-11-01, 1594 GL errors). So:
 *   1. shadow2DProjEXT(s, c) becomes shadow2DEXT(s, c.xyz / c.w) -- the
 *      same lookup, the projection done by hand;
 *   2. a shader that still fails to compile is compiled again with every
 *      shadow lookup answering "lit" (1.0): those surfaces lose their real-
 *      time shadow instead of not being drawn at all.
 * Which one took is logged per shader. (An ESSL 3.00 shader, should Unity
 * send one, gets texture/textureProj instead.)
 *
 * THE PICTURE (tro_view.c). The game draws a portrait picture into the left
 * of the landscape framebuffer; on the default framebuffer, viewport,
 * scissor, blits and reads are moved right by tro_view_x(). The viewport and
 * scissor the game last asked for are re-applied when it switches between
 * the default framebuffer and its own (it skips setting one it believes
 * set). Before each swap the bars at the sides are painted black, and the
 * menus' pointer is drawn (tro_cursor.c).
 *
 * With [debug] dump_failed_shaders, the source and the driver's message of
 * every shader that fails to compile (the first 32) are appended to
 * <game folder>/shaders_failed.txt. MIT.
 */
#include <GLES2/gl2.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dcr_config.h"
#include "dcr_path.h"
#include "tro_view.h"
#include "util.h"

#define FB_ANY 0x8D40  /* GL_FRAMEBUFFER */
#define FB_READ 0x8CA8 /* GL_READ_FRAMEBUFFER */
#define FB_DRAW 0x8CA9 /* GL_DRAW_FRAMEBUFFER */
#define FB_READ_BINDING 0x8CAA

/* ================================================================ shaders */
typedef void (*shader_source_fn)(GLuint, GLsizei, const GLchar *const *, const GLint *);
typedef void (*compile_shader_fn)(GLuint);
static shader_source_fn r_glShaderSource;
static compile_shader_fn r_glCompileShader;

static const char k_es3_shadow[] = "#define shadow2DEXT(s, c) texture(s, c)\n"
                                   "#define shadow2DProjEXT(s, c) textureProj(s, c)\n";
static const char k_es2_proj[] = "#define shadow2DProjEXT(s, c) shadow2DEXT(s, (c).xyz / (c).w)\n";
static const char k_unlit[] = "#define shadow2DEXT(s, c) 1.0\n"
                              "#define shadow2DProjEXT(s, c) 1.0\n";

/* The #version line's number (100 when there is none), and where the text
 * after that line starts. */
static int glsl_version(const char *src, size_t *after) {
  const char *v = strstr(src, "#version");
  if (!v) {
    *after = 0;
    return 100;
  }
  const char *nl = strchr(v, '\n');
  *after = nl ? (size_t)(nl + 1 - src) : strlen(src);
  return atoi(v + 8);
}

/* src with `add` after its #version line: malloc'd, NULL if out of memory. */
static char *with_defines(const char *src, const char *add) {
  size_t at, n = strlen(src), an = strlen(add);
  glsl_version(src, &at);
  char *out = malloc(n + an + 1);
  if (out) {
    memcpy(out, src, at);
    memcpy(out + at, add, an);
    memcpy(out + at + an, src + at, n - at + 1);
  }
  return out;
}

/* The shadow shaders' original sources, kept until they have compiled (a
 * handful: Unity's lights and shadow collectors). */
#define KEEP 16
static struct {
  GLuint sh;
  char *src;
} g_keep[KEEP];

static void keep(GLuint sh, char *src) {
  for (int i = 0; i < KEEP; i++)
    if (!g_keep[i].src || g_keep[i].sh == sh) {
      free(g_keep[i].src);
      g_keep[i].sh = sh;
      g_keep[i].src = src;
      return;
    }
  free(src); /* full: that one gets no second try */
}

static char *take(GLuint sh) {
  for (int i = 0; i < KEEP; i++)
    if (g_keep[i].src && g_keep[i].sh == sh) {
      char *s = g_keep[i].src;
      g_keep[i].src = NULL;
      return s;
    }
  return NULL;
}

static void source1(GLuint sh, const char *s) { r_glShaderSource(sh, 1, (const GLchar *const *)&s, NULL); }

static void w_glShaderSource(GLuint sh, GLsizei count, const GLchar *const *str, const GLint *len) {
  size_t total = 0;
  for (GLsizei i = 0; i < count; i++)
    total += (len && len[i] >= 0) ? (size_t)len[i] : strlen(str[i]);
  char *src = malloc(total + 1);
  if (!src) {
    r_glShaderSource(sh, count, str, len);
    return;
  }
  size_t o = 0;
  for (GLsizei i = 0; i < count; i++) {
    size_t n = (len && len[i] >= 0) ? (size_t)len[i] : strlen(str[i]);
    memcpy(src + o, str[i], n);
    o += n;
  }
  src[o] = 0;

  size_t at;
  const char *add = NULL;
  free(take(sh)); /* a shader object given new source: forget the old */
  if (strstr(src, "shadow2D")) {
    if (glsl_version(src, &at) >= 300)
      add = k_es3_shadow;
    else if (strstr(src, "shadow2DProjEXT"))
      add = k_es2_proj;
  }
  char *out = add ? with_defines(src, add) : NULL;
  source1(sh, out ? out : src);
  free(out);
  if (strstr(src, "shadow2D"))
    keep(sh, src);
  else
    free(src);
}

static void dump_failed(GLuint sh) {
  static int dumped;
  if (dumped >= 32)
    return;
  dumped++;
  GLint srclen = 0, loglen = 0;
  glGetShaderiv(sh, GL_SHADER_SOURCE_LENGTH, &srclen);
  glGetShaderiv(sh, GL_INFO_LOG_LENGTH, &loglen);
  char *src = malloc((size_t)srclen + 1), *log = malloc((size_t)loglen + 1);
  char path[300];
  snprintf(path, sizeof path, "%s/shaders_failed.txt", dcr_game_root());
  FILE *f = fopen(path, "a");
  if (src && log && f) {
    src[0] = log[0] = 0;
    glGetShaderSource(sh, srclen + 1, NULL, src);
    glGetShaderInfoLog(sh, loglen + 1, NULL, log);
    fprintf(f, "===== shader %u: compile failed\n%s\n----- source\n%s\n\n", sh, log, src);
    debugPrintf("[gl] shader %u failed to compile: its source is in shaders_failed.txt\n", sh);
  }
  if (f)
    fclose(f);
  free(src);
  free(log);
}

static int compiled(GLuint sh) {
  GLint ok = GL_FALSE;
  glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
  return ok == GL_TRUE;
}

static void w_glCompileShader(GLuint sh) {
  r_glCompileShader(sh);
  char *orig = take(sh);
  if (!orig) {
    if (dcr_config()->dump_shaders && !compiled(sh))
      dump_failed(sh);
    return;
  }
  static int told;
  if (compiled(sh)) {
    if (told++ < 8)
      debugPrintf("[gl] shader %u: shadow lookups compiled (shadow2DProjEXT by hand)\n", sh);
  } else {
    if (dcr_config()->dump_shaders)
      dump_failed(sh);
    char *unlit = with_defines(orig, k_unlit);
    if (unlit) {
      source1(sh, unlit);
      r_glCompileShader(sh);
      free(unlit);
    }
    int ok = compiled(sh);
    if (told++ < 8)
      debugPrintf("[gl] shader %u: Mesa took no shadow lookup; compiled again without them: %s\n", sh,
                  ok ? "ok (no real-time shadow there)" : "FAILED");
    if (!ok && dcr_config()->dump_shaders)
      dump_failed(sh);
  }
  free(orig);
}

/* ============================================================ the picture */
typedef void (*bind_fb_fn)(GLenum, GLuint);
typedef void (*rect_fn)(GLint, GLint, GLsizei, GLsizei);
typedef void (*blit_fn)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
typedef void (*read_fn)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *);
typedef void (*copy_sub_fn)(GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei);
typedef void (*copy_fn)(GLenum, GLint, GLenum, GLint, GLint, GLsizei, GLsizei, GLint);
typedef void (*get_int_fn)(GLenum, GLint *);
static bind_fb_fn r_glBindFramebuffer;
static rect_fn r_glViewport, r_glScissor;
static blit_fn r_glBlitFramebuffer;
static read_fn r_glReadPixels;
static copy_sub_fn r_glCopyTexSubImage2D;
static copy_fn r_glCopyTexImage2D;
static get_int_fn r_glGetIntegerv;

static int g_draw0 = 1, g_read0 = 1; /* the default framebuffer bound for drawing / reading */
static GLint g_vp[4], g_sc[4];       /* as the game last asked for them */
static int g_vp_set, g_sc_set;

static int dx(void) { return g_draw0 ? tro_view_x() : 0; }
static int rx(void) { return g_read0 ? tro_view_x() : 0; }

static void w_glViewport(GLint x, GLint y, GLsizei w, GLsizei h) {
  g_vp[0] = x, g_vp[1] = y, g_vp[2] = w, g_vp[3] = h, g_vp_set = 1;
  r_glViewport(x + dx(), y, w, h);
}

static void w_glScissor(GLint x, GLint y, GLsizei w, GLsizei h) {
  g_sc[0] = x, g_sc[1] = y, g_sc[2] = w, g_sc[3] = h, g_sc_set = 1;
  r_glScissor(x + dx(), y, w, h);
}

static void w_glBindFramebuffer(GLenum target, GLuint fb) {
  r_glBindFramebuffer(target, fb);
  int was = g_draw0;
  if (target == FB_ANY || target == FB_DRAW)
    g_draw0 = fb == 0;
  if (target == FB_ANY || target == FB_READ)
    g_read0 = fb == 0;
  if (was != g_draw0 && tro_view_x()) {
    if (g_vp_set)
      r_glViewport(g_vp[0] + dx(), g_vp[1], g_vp[2], g_vp[3]);
    if (g_sc_set)
      r_glScissor(g_sc[0] + dx(), g_sc[1], g_sc[2], g_sc[3]);
  }
}

static void w_glBlitFramebuffer(GLint sx0, GLint sy0, GLint sx1, GLint sy1, GLint dx0, GLint dy0, GLint dx1,
                                GLint dy1, GLbitfield mask, GLenum filter) {
  r_glBlitFramebuffer(sx0 + rx(), sy0, sx1 + rx(), sy1, dx0 + dx(), dy0, dx1 + dx(), dy1, mask, filter);
}

static void w_glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum type, void *px) {
  r_glReadPixels(x + rx(), y, w, h, fmt, type, px);
}

static void w_glCopyTexSubImage2D(GLenum t, GLint lvl, GLint xo, GLint yo, GLint x, GLint y, GLsizei w, GLsizei h) {
  r_glCopyTexSubImage2D(t, lvl, xo, yo, x + rx(), y, w, h);
}

static void w_glCopyTexImage2D(GLenum t, GLint lvl, GLenum fmt, GLint x, GLint y, GLsizei w, GLsizei h, GLint b) {
  r_glCopyTexImage2D(t, lvl, fmt, x + rx(), y, w, h, b);
}

/* The game reading back a viewport or scissor box gets its own numbers. */
static void w_glGetIntegerv(GLenum pname, GLint *v) {
  r_glGetIntegerv(pname, v);
  if (v && (pname == GL_VIEWPORT || pname == GL_SCISSOR_BOX))
    v[0] -= dx();
}

void tro_cursor_draw(void); /* tro_cursor.c */

static void paint_bars(void) {
  int ox = tro_view_x();
  if (!ox)
    return;
  int vw, sw, sh;
  tro_view_size(&vw, NULL);
  tro_screen_size(&sw, &sh);
  GLint draw = 0, box[4];
  GLfloat cc[4];
  GLboolean mask[4], sc = glIsEnabled(GL_SCISSOR_TEST);
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &draw);
  glGetIntegerv(GL_SCISSOR_BOX, box);
  glGetFloatv(GL_COLOR_CLEAR_VALUE, cc);
  glGetBooleanv(GL_COLOR_WRITEMASK, mask);
  if (draw)
    glBindFramebuffer(FB_DRAW, 0);
  glEnable(GL_SCISSOR_TEST);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
  glScissor(0, 0, ox, sh);
  glClear(GL_COLOR_BUFFER_BIT);
  glScissor(ox + vw, 0, sw - ox - vw, sh);
  glClear(GL_COLOR_BUFFER_BIT);
  glScissor(box[0], box[1], box[2], box[3]);
  glClearColor(cc[0], cc[1], cc[2], cc[3]);
  glColorMask(mask[0], mask[1], mask[2], mask[3]);
  if (!sc)
    glDisable(GL_SCISSOR_TEST);
  if (draw)
    glBindFramebuffer(FB_DRAW, (GLuint)draw);
}

/* The bars, then the menus' pointer over everything. Called straight into
 * Mesa, so none of the wrappers above sees these calls. */
void port_gl_before_swap(void) {
  paint_bars();
  tro_cursor_draw();
}

/* ================================================================== hook */
uintptr_t port_gl_wrap(const char *name, uintptr_t real) {
  if (!real)
    return 0;
#define W(fn)                  \
  if (!strcmp(name, #fn)) {    \
    r_##fn = (void *)real;     \
    return (uintptr_t)w_##fn;  \
  }
  W(glShaderSource) W(glCompileShader)
  W(glBindFramebuffer) W(glViewport) W(glScissor) W(glBlitFramebuffer) W(glReadPixels)
  W(glCopyTexSubImage2D) W(glCopyTexImage2D) W(glGetIntegerv)
#undef W
  return 0;
}
