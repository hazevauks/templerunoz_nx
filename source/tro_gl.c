/* tro_gl.c -- the game's shaders, made acceptable to Mesa's GLSL compiler
 * (the runtime's GL layer calls port_gl_wrap for every gl* the engine looks
 * up).
 *
 * SHADOW LOOKUPS. The context is OpenGL ES 3.2, so Unity 5.3 compiles its
 * ES 2 shaders as ESSL 3.00 (it prefixes "#version 300 es" and upgrades the
 * built-ins). The shadow ones still call shadow2DProjEXT / shadow2DEXT, the
 * GL_EXT_shadow_samplers functions of ESSL 1.00, which ESSL 3.00 does not
 * have: there they are textureProj / texture on a sampler2DShadow. Mobile
 * drivers let that pass; Mesa rejects the shader ("no function with name
 * 'shadow2DProjEXT'", then the cascade of mix()/clamp() errors on its
 * result: 1594 GL errors in the first hardware log). So a shader that uses
 * them gets the 3.00 equivalents as macros right after its #version line; an
 * ESSL 1.00 one that forgot the extension gets its #extension line. Nothing
 * else in any shader changes.
 *
 * With [debug] dump_failed_shaders, the source and the driver's message of
 * every shader that still fails to compile (the first 32) are appended to
 * <game folder>/shaders_failed.txt. MIT.
 */
#include <GLES2/gl2.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dcr_config.h"
#include "dcr_path.h"
#include "util.h"

typedef void (*shader_source_fn)(GLuint, GLsizei, const GLchar *const *, const GLint *);
typedef void (*compile_shader_fn)(GLuint);
static shader_source_fn r_glShaderSource;
static compile_shader_fn r_glCompileShader;

static const char k_es3_shadow[] = "#define shadow2DEXT(s, c) texture(s, c)\n"
                                   "#define shadow2DProjEXT(s, c) textureProj(s, c)\n";
static const char k_es2_shadow[] = "#extension GL_EXT_shadow_samplers : enable\n";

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

  const char *add = NULL;
  size_t at = 0;
  if (strstr(src, "shadow2D")) {
    int ver = glsl_version(src, &at);
    if (ver >= 300)
      add = k_es3_shadow;
    else if (!strstr(src, "GL_EXT_shadow_samplers"))
      add = k_es2_shadow;
  }
  if (!add) {
    r_glShaderSource(sh, 1, (const GLchar *const *)&src, NULL);
    free(src);
    return;
  }
  size_t an = strlen(add);
  char *out = malloc(total + an + 1);
  if (!out) {
    r_glShaderSource(sh, 1, (const GLchar *const *)&src, NULL);
    free(src);
    return;
  }
  memcpy(out, src, at);
  memcpy(out + at, add, an);
  memcpy(out + at + an, src + at, total - at + 1);
  static int told;
  if (told++ < 4)
    debugPrintf("[gl] shader %u: shadow lookups given to Mesa as %s\n", sh,
                add == k_es3_shadow ? "ESSL 3.00 texture/textureProj" : "GL_EXT_shadow_samplers");
  r_glShaderSource(sh, 1, (const GLchar *const *)&out, NULL);
  free(out);
  free(src);
}

static void dump_failed(GLuint sh) {
  static int dumped;
  GLint ok = GL_TRUE, srclen = 0, loglen = 0;
  glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
  if (ok || dumped >= 32)
    return;
  dumped++;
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

static void w_glCompileShader(GLuint sh) {
  r_glCompileShader(sh);
  if (dcr_config()->dump_shaders)
    dump_failed(sh);
}

uintptr_t port_gl_wrap(const char *name, uintptr_t real) {
  if (!real)
    return 0;
  if (!strcmp(name, "glShaderSource")) {
    r_glShaderSource = (shader_source_fn)real;
    return (uintptr_t)w_glShaderSource;
  }
  if (!strcmp(name, "glCompileShader")) {
    r_glCompileShader = (compile_shader_fn)real;
    return (uintptr_t)w_glCompileShader;
  }
  return 0;
}
