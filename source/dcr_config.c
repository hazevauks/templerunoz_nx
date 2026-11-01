/* dcr_config.c -- Temple Run: Oz's settings: config.ini's options, on the
 * runtime's INI engine (runtime/source/rt_cfg.c).
 *
 * The file header is the runtime's default, "# Temple Run: Oz for Switch --
 * settings." (PORT_TITLE). Keep the keys, their order and defaults once a
 * build has shipped: players' config.ini files are read back with them. MIT.
 */
#include <switch.h>

#include "dcr_config.h"
#include "rt_cfg.h"
#include "util.h"

static DcrConfig g_cfg = {.res_w = 1280, .res_h = 720, .boost = 1, .gestures = 1, .tilt = 1, .ad_rewards = 1};

const DcrConfig *dcr_config(void) { return &g_cfg; }

static const CfgOpt k_opts[] = {
    {"game", "ad_rewards", "true",
     "The continue after a fall that the game gives for watching a video:\n"
     "# offered, and given without the video (there are no ads here). false:\n"
     "# no video button, as on a phone with no connection.",
     CFG_BOOL, NULL, &g_cfg.ad_rewards},
    {"controls", "buttons_make_swipes", "true",
     "The controller plays the game's swipes: A, B, up (D-pad or stick) jump;\n"
     "# down slides; left/right (D-pad, stick, L/R) turn and change lane; X or Y\n"
     "# spends the power-up (the double tap). false: touch only.",
     CFG_BOOL, NULL, &g_cfg.gestures},
    {"controls", "tilt_with_zl_zr", "true",
     "ZL tilts left and ZR tilts right, as turning the phone would (coins at\n"
     "# the side of the path, the balloon). The game's own Settings may turn\n"
     "# tilt off too.",
     CFG_BOOL, NULL, &g_cfg.tilt},
    CFG_ROW_RESOLUTION("auto",
                       "Rendering resolution: auto (1080 if docked when the game starts, 720 in\n"
                       "# handheld), 1080 or 720. The Switch scales the picture to the screen either\n"
                       "# way."),
    {"display", "aspect", "9:16",
     "The shape of the game's picture, centred with black bars at the sides:\n"
     "# 9:16 (a phone held upright, as the game was made for), 3:4 (a tablet's:\n"
     "# a bigger picture) or 16:9 (the whole screen; some menus then show\n"
     "# panels that should wait off-screen).",
     CFG_CHOICE, "9:16,3:4,16:9", &g_cfg.aspect},
    CFG_ROW_BOOST("CPU at 1785 MHz while the game starts (until its title menu, through\n"
                  "# the logos) and inside loading frames (those over 50 ms), normal otherwise.",
                  &g_cfg.boost),
    CFG_ROW_GL_SELFTEST(&g_cfg.gl_selftest),
    {"debug", "profile_long_frames", "false",
     "Write where the time goes in frames over 100 ms (loading) to debug.log.\n"
     "# It slows those frames down a little: leave off unless asked for a log.",
     CFG_BOOL, NULL, &g_cfg.profile},
    CFG_ROW_BOOT_LOG("Show the start-up log on screen at every launch. Off: the screen stays\n"
                     "# dark until the game draws, and the log appears only while something is\n"
                     "# being set up or updated (first launch, a new APK or NRO).",
                     &g_cfg.boot_log),
    CFG_ROW_LOG_JNI("Write every Java call the game makes to debug.log (for a bug report).", &g_cfg.log_jni),
    {"debug", "capture_with_minus", "false",
     "Minus saves the next frame as capture-NNN.bmp in this folder (the game\n"
     "# stops for a few seconds while it is written).",
     CFG_BOOL, NULL, &g_cfg.capture_minus},
    {"debug", "dump_failed_shaders", "false",
     "Write the source of every shader the graphics driver rejects to\n"
     "# shaders_failed.txt in this folder (for a bug report about graphics).",
     CFG_BOOL, NULL, &g_cfg.dump_shaders},
};

static void apply(void) {
  const RtConfig *rt = rt_config();
  g_cfg.res_w = rt->res_w;
  g_cfg.res_h = rt->res_h;
  int docked = appletGetOperationMode() == AppletOperationMode_Console;
  debugPrintf("[config] %dx%d (%s, %s), aspect %s, buttons make swipes %s, ZL/ZR tilt %s, video rewards %s, "
              "CPU boost %s, profiler %s, Java call log %s\n",
              g_cfg.res_w, g_cfg.res_h, rt_config_get("display", "resolution"), docked ? "docked" : "handheld",
              rt_config_get("display", "aspect"), g_cfg.gestures ? "on" : "off", g_cfg.tilt ? "on" : "off",
              g_cfg.ad_rewards ? "on" : "off", g_cfg.boost ? "on" : "off", g_cfg.profile ? "on" : "off",
              g_cfg.log_jni ? "on" : "off");
}

/* Defaults that changed ([config] version records the file's format; a file
 * without the line is format 1). */
static const CfgMigrate k_migrate[] = {
    /* version 1 (test builds of 2026-11-01) had the video rewards off */
    {"game", "ad_rewards", "false", "true", 2},
};

static const CfgTable k_table = {
    .opts = k_opts,
    .nopts = CFG_COUNT(k_opts),
    .migrate = k_migrate,
    .nmigrate = CFG_COUNT(k_migrate),
    .version = 2,
    .apply = apply,
};

void dcr_config_load(void) { rt_config_load(&k_table); }
