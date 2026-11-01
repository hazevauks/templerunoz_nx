/* dcr_config.h -- the user's settings, from <game folder>/config.ini (dcr_config.c). */
#ifndef DCR_USER_CONFIG_H
#define DCR_USER_CONFIG_H

typedef struct {
  int res_w, res_h; /* [display] resolution: 1080 / 720 / auto */
  int aspect;       /* [display] aspect: 0 9:16, 1 3:4, 2 16:9 (tro_view.c) */
  int boost;        /* [performance] boost_cpu_when_loading */
  int gl_selftest;  /* [debug] gl_selftest */
  int profile;      /* [debug] profile_long_frames */
  int boot_log;     /* [debug] boot_log_on_screen */
  int log_jni;      /* [debug] log_java_calls */
  int gestures;     /* [controls] buttons_make_swipes */
  int tilt;         /* [controls] tilt_with_zl_zr */
  int ad_rewards;   /* [game] ad_rewards (tro_ads.c) */
  int capture_minus; /* [debug] capture_with_minus */
  int dump_shaders;  /* [debug] dump_failed_shaders */
} DcrConfig;

/* Read config.ini (writing it with the defaults, or adding missing options,
 * first). Early in main(); the defaults hold until then. */
void dcr_config_load(void);
const DcrConfig *dcr_config(void);

#endif
