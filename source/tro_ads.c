/* tro_ads.c -- the reward the game gives for watching an ad, without the ad
 * (as dantheman_nx does for Dan the Man).
 *
 * Temple Run: Oz has one rewarded video: the continue after a fall
 * (ResurrectMenu's video button, a limited number per run). The game asks
 * Disney's ad layer (MCAdsBinding), which asks MoPub's Java plugin,
 * com.mopub.mobileads.MoPubUnityPlugin:
 *   isRewardedVideoReady(adUnit)  the button is shown only when this is true;
 *   showRewardedVideo(adUnit)     after GameController.PlayRewardedVideo has
 *                                 paused the music and registered its handlers;
 * and the plugin answers through UnitySendMessage to the "MCAdsManager"
 * object:
 *   onRewardedVideoClosed     -> GameController.OnRewardedVideoAdComplete: the
 *                                music back, the menu told the video ended;
 *   onRewardedVideoCompleted  -> GameController.OnRewardedVideoReward: the
 *                                continue, then the handlers unregistered.
 * So "closed" goes first: after the reward the closing would reach no one and
 * the music would stay paused.
 *
 * With [game] ad_rewards (off by default) a video is always "ready" and
 * showing one is those two answers, 1/3 s later. Off, the plugin stays
 * unanswered, as before: no video button. Interstitial ads (no reward) are
 * never shown either way. MIT.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dcr_config.h"
#include "jni.h"
#include "so_util.h"
#include "util.h"

extern so_module unity_mod;

#define DELAY_FRAMES 20

static volatile int g_pending = -1;
static char g_unit[96];

typedef void (*send_message_fn)(const char *obj, const char *method, const char *msg);

jvalue tro_ads_isRewardedVideoReady(JObj *self, const jvalue *a, const JMethod *m) {
  return jv_z(dcr_config()->ad_rewards);
}

jvalue tro_ads_showRewardedVideo(JObj *self, const jvalue *a, const JMethod *m) {
  if (dcr_config()->ad_rewards && g_pending < 0) {
    snprintf(g_unit, sizeof g_unit, "%s", jni_utf(a[0].l));
    g_pending = DELAY_FRAMES;
    debugPrintf("[ads] a rewarded video asked for: its reward, without the video\n");
  }
  return jv_none();
}

/* Once a frame, on the engine's thread (dcr_boot.c). */
void tro_ads_frame(void) {
  if (g_pending < 0 || --g_pending > 0)
    return;
  g_pending = -1;
  send_message_fn send = (send_message_fn)so_try_find_addr_rx(&unity_mod, "UnitySendMessage");
  if (!send) {
    debugPrintf("[ads] libunity has no UnitySendMessage: no reward\n");
    return;
  }
  send("MCAdsManager", "onRewardedVideoClosed", g_unit);
  send("MCAdsManager", "onRewardedVideoCompleted", g_unit);
  debugPrintf("[ads] the video \"ended\": the game was told closed, then completed\n");
}
