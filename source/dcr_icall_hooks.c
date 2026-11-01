/* dcr_icall_hooks.c -- wrap selected Unity internal calls (icalls) by name.
 *
 * Every icall reaches Mono through mono_add_internal_call(name, fn): Unity
 * 5.3's libunity imports it from libmono (5.6's looks it up with dlsym), and
 * both ways pass through port_import_interpose (so_util.c, bionic_dl.c),
 * which hands the engine add_icall() instead. That substitutes a wrapper for
 * the names below and passes everything on, with no version-specific offsets.
 *
 * Wrapped here (from dcr_sea_nx, where both were seen on hardware):
 *   AssetBundle::LoadFromMemory(byte[], uint)
 *     Logs the size. Given fewer than 13 bytes -- not even an AssetBundle
 *     header -- Unity's decoder thread polls for more data for ever while the
 *     caller waits on it. Such a call now returns null at once: to the C#
 *     caller that is "not a valid asset bundle", which games handle.
 *   Networking.UnityWebRequest::SetUrl(string)
 *     Logs every request URL, so the log shows where the game's data
 *     requests go.
 * MIT.
 */
#include <stdio.h>
#include <string.h>
#include <switch.h>

#include "util.h"

/* Mono 2.x, 32-bit: MonoArray = {vtable, sync, bounds, max_length, data...};
 * MonoString = {vtable, sync, int length, uint16 chars[]}. */
static uint32_t mono_array_len(const void *a) { return a ? *(const uint32_t *)((const char *)a + 12) : 0; }

static void mono_string_ascii(const void *s, char *out, size_t cap) {
  size_t o = 0;
  if (s) {
    int32_t len = *(const int32_t *)((const char *)s + 8);
    const uint16_t *c = (const uint16_t *)((const char *)s + 12);
    for (int32_t i = 0; i < len && o + 1 < cap; i++)
      out[o++] = c[i] < 0x80 ? (char)c[i] : '?';
  }
  out[o] = 0;
}

typedef void *(*load_from_memory_fn)(void *bytes, uint32_t crc);
static load_from_memory_fn o_LoadFromMemory;
static void *w_LoadFromMemory(void *bytes, uint32_t crc) {
  uint32_t len = mono_array_len(bytes);
  debugPrintf("[bundle] AssetBundle.LoadFromMemory(%lu bytes, crc %lu)\n", (unsigned long)len,
              (unsigned long)crc);
  if (len < 13) {
    debugPrintf("[bundle]   too short for an AssetBundle header: returning null (Unity's "
                "decoder would wait for more data for ever)\n");
    return NULL;
  }
  return o_LoadFromMemory(bytes, crc);
}

typedef int (*set_url_fn)(void *self, void *url);
static set_url_fn o_SetUrl;
static int w_SetUrl(void *self, void *url) {
  char buf[400];
  mono_string_ascii(url, buf, sizeof buf);
  static int logged;
  if (logged++ < 64)
    debugPrintf("[web] UnityWebRequest url = %s\n", buf);
  return o_SetUrl(self, url);
}

static const struct {
  const char *name;
  void *wrapper;
  void **orig;
} g_wrap[] = {
    {"UnityEngine.AssetBundle::LoadFromMemory", (void *)w_LoadFromMemory, (void **)&o_LoadFromMemory},
    {"UnityEngine.Networking.UnityWebRequest::SetUrl", (void *)w_SetUrl, (void **)&o_SetUrl},
};

typedef void (*add_icall_fn)(const char *name, const void *fn);
static add_icall_fn g_real_add;

/* Names may carry a "(signature)" suffix: compare up to it. */
static int same_icall(const char *reg, const char *want) {
  size_t n = strlen(want);
  return !strncmp(reg, want, n) && (reg[n] == 0 || reg[n] == '(');
}

static void add_icall(const char *name, const void *fn) {
  for (unsigned i = 0; i < sizeof g_wrap / sizeof g_wrap[0]; i++)
    if (name && same_icall(name, g_wrap[i].name) && fn != g_wrap[i].wrapper) {
      *g_wrap[i].orig = (void *)fn;
      fn = g_wrap[i].wrapper;
      debugPrintf("[icall] wrapped %s\n", name);
      break;
    }
  g_real_add(name, fn);
}

/* so_util.c / bionic_dl.c: every import bound to another module's export,
 * and every dlsym into one, passes through here. */
void *port_import_interpose(const char *sym, void *real) {
  if (real && !strcmp(sym, "mono_add_internal_call")) {
    g_real_add = (add_icall_fn)real;
    return (void *)add_icall;
  }
  return real;
}
