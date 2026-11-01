/* port_config.h -- Temple Run: Oz's settings for the android32 runtime.
 *
 * Macros only: the runtime's C files, its assembly and the launcher all read
 * this (runtime/source/rt_settings.h). What each setting does is next to its
 * default in the runtime; runtime/docs/ lists them all. The Unity/Mono values
 * are dcr_sea_nx's (Unity 5.6, the same engine family), where each was
 * proven on hardware. MIT.
 */
#ifndef PORT_CONFIG_H
#define PORT_CONFIG_H

/* ------------------------------------------------------------------ the game */
#define PORT_TITLE    "Temple Run: Oz"
#define PORT_NAME     "templerunoz_nx"
#define PORT_PACKAGE  "com.disney.TempleRunOz.goo"
#define PORT_BANNER   "templerunoz_nx: Temple Run: Oz (1.7.0; Unity 5.3.5f1 / Mono, armeabi-v7a)"
/* libmain + libunity + libmono end to end: ~21 MB mapped (libunity 17 MB) */
#define PORT_SO_REGION_BYTES (32u * 1024 * 1024)

/* The APK, by what is in it (any file name): it holds the engine; of
 * several, the one that is this game at the version the port is made for. */
#define PORT_APK_DESC "Temple Run: Oz 1.7.0 (com.disney.TempleRunOz.goo, armeabi-v7a)"
#define PORT_APK_ROLES                                                                     \
  {.what = "the game", .need = (const char *const[]){"lib/armeabi-v7a/libunity.so", NULL}, \
   .package = "com.disney.TempleRunOz.goo", .version_code = 78, .flags = RT_APK_PACKAGE_BONUS}
#define PORT_LAUNCHER_START_NOTE "(the first start unpacks the game's libraries from the APK)"

/* ------------------------------------------------------------------ libc */
#define RT_EXTRA_ENV        "MONO_DEBUG=explicit-null-checks" /* load-bearing: Mono without SIGSEGV */
#define RT_DL_HAS_OPENSLES  0 /* FMOD falls back to its Java output (dcr_audio.c) */
#define RT_ZLIB_HOLDBACK    0

/* ------------------------------------------------------------------ JNI, NDK */
#define RT_JNI_UNHANDLED_INSTANCE_SINGLETON   1 /* Unity's C# plugins */
#define RT_JNI_UNHANDLED_BUILDER_RETURNS_SELF 1
#define RT_LOOPER_MAIN_IMPLICIT               0

/* ------------------------------------------------------------------ frames */
#define RT_GL_SWAP_ENDS_FRAME 0 /* the frame is nativeRender (dcr_boot.c) */
#define RT_CAPTURE_TRIES      300
#define RT_BOOST_LAUNCH_AFTER_PICTURE_MS 25000
#define RT_MAIN_THREAD_NAME   "UnityMain"
#define RT_PAD_MAX_PLAYERS    1

/* ------------------------------------------------------------------ watchdog */
#define RT_WATCHDOG_PRIO 0x1C
#define RT_WATCHDOG_CORE 2
#define RT_WATCHDOG_BOOT 1

/* ------------------------------------------------------------------ files */
#define RT_PATH_CWD_RELATIVE   0
#define RT_DIRCACHE            0 /* Mono probes and writes under data/ */
#define RT_MANIFEST_LOG_PREFIX "unity"
#define RT_EMU_FIXUPS          0 /* its self-fix runs after the module fix (dcr_main.c) */

#endif
