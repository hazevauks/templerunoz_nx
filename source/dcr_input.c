/* dcr_input.c -- Switch touchscreen and controllers -> Android input events.
 *
 * From dcr_sea_nx. Unity (5.3 as 5.6 and 2017.4) takes input as
 * UnityPlayer.nativeInjectEvent(InputEvent) and
 * reads the event back through JNI getters (jni_android.c serves those from the
 * DcrMotion / DcrKey payload). Events are injected on the main thread just
 * before nativeRender, which is where the engine drains its input queue.
 *
 * TOUCH: every panel finger is a pointer, with Android's action protocol:
 * ACTION_DOWN for the first finger, ACTION_POINTER_DOWN/UP (index in bits
 * 8-15) for the others, ACTION_MOVE carrying all pointers, ACTION_UP for the
 * last. The panel is 1280x720; touches are scaled to the view (the rendering
 * size, 1920x1080 by default -- config.ini), top-left origin, as on a phone.
 *
 * CONTROLLERS: Temple Run: Oz is played with swipes, a double tap and the
 * phone's tilt, and its menus with a finger; it has no gamepad code. So the
 * controller works through the touch screen and Android's BACK key only:
 *   in a run (tro_in_run)   the gestures (swipes, double tap), ZL/ZR tilt,
 *                           + / - BACK (pause and resume);
 *   anywhere else           a pointer (sticks, D-pad) with A as the finger
 *                           under it, B / + / - BACK.
 * With [debug] capture_with_minus, Minus also saves the next frame to the SD
 * card (gl_mesa.c), for looking at exactly what the game drew.
 *
 * WIRELESS CONTROLLERS: which player slots may take a controller is the
 * application's call (hid SetSupportedNpadIdType); a controller with no slot to
 * go to -- Joy-Cons taken off the console, a Pro Controller -- keeps
 * searching. padConfigureInput() sends that list, but libnx32 is built for
 * arm-none-eabi, whose enums are as small as their values allow
 * (Tag_ABI_enum_size: small): HidNpadIdType is one byte, so the list {No1..No8,
 * Handheld} left as 9 bytes, which hid reads as two 32-bit IDs, 0x03020100 and
 * 0x07060504 -- no real player slot. The call still succeeded, so attached
 * Joy-Cons (the handheld slot) kept working and nothing else could connect
 * (hardware 2026-09-25). set_supported_npad_ids() sends the list again, as
 * 32-bit IDs.
 *
 * ONE PLAYER: the game has one character, so one controller drives it --
 * player 1. Any slot may connect (switching controllers needs no
 * disconnecting first), but only the first of these that is connected plays:
 *   player 1, then the attached Joy-Cons (handheld), then players 2-8.
 * So a controller connecting as player 1 takes over from the attached
 * Joy-Cons, as on a Switch; the attached Joy-Cons play when there is no
 * player 1; and if player 1 disconnects, the next controller in line plays
 * rather than none. Each slot is read on its own (libnx's padInitializeAny
 * would OR every controller together); presses and releases are worked out
 * against what the game last saw, so control changing hands mid-press
 * releases the old controller's buttons instead of leaving them stuck.
 *
 * LATENCY: this runs once per frame, just before nativeRender, whose first
 * step drains these events (dcr_boot.c).
 * MIT.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

#include "dcr_config.h"
#include "dcr_input.h"
#include "dcr_jni_unity.h"
#include "dcr_time.h"
#include "gl_layer.h"
#include "rt_window.h"
#include "tro_view.h"
#include "util.h"

#define AM_DOWN 0
#define AM_UP 1
#define AM_MOVE 2
#define AM_POINTER_DOWN 5
#define AM_POINTER_UP 6
#define SRC_TOUCH 0x1002

/* MotionEvent.AXIS_* */
#define AXIS_X 0
#define AXIS_Y 1
#define AXIS_Z 11
#define AXIS_RZ 14
#define AXIS_HAT_X 15
#define AXIS_HAT_Y 16
#define AXIS_LTRIGGER 17
#define AXIS_RTRIGGER 18
#define AXIS_GAS 22
#define AXIS_BRAKE 23

const int dcr_pad_axes[] = {AXIS_X,     AXIS_Y,         AXIS_Z,         AXIS_RZ,  AXIS_HAT_X,
                            AXIS_HAT_Y, AXIS_LTRIGGER, AXIS_RTRIGGER, AXIS_GAS, AXIS_BRAKE};
const int dcr_pad_naxes = sizeof dcr_pad_axes / sizeof dcr_pad_axes[0];

typedef jboolean (*fn_inject)(void *env, void *thiz, void *event);
static fn_inject g_inject;
static void *g_thiz;
/* one PadState per slot: players 1-8 (index 0-7), handheld (8) */
#define NSLOTS 9
static PadState g_pads[NSLOTS];
static u64 g_held_sent;   /* buttons the game has seen held */
static int g_ready;
static float g_view_sx = 1.0f, g_view_sy = 1.0f; /* panel -> view */

/* current pointers as the engine last saw them */
static DcrMotion g_cur;
static int64_t g_down_ms;
#define C_IDLE_S 6.0f
static float g_c_idle = C_IDLE_S; /* seconds the menus' pointer has been left alone */
static u64 g_ts_held; /* buttons the test script holds (see ts_frame) */

static int64_t now_ms(void) { return (int64_t)(dcr_monotonic_ns() / 1000000ull); }

/* hid SetSupportedNpadIdType (command 102), with 32-bit IDs: players 1-8 and
 * handheld (see the notes at the top). */
static Result set_supported_npad_ids(void) {
  static const u32 ids[] = {0, 1, 2, 3, 4, 5, 6, 7, 0x20};
  u64 aruid = appletGetAppletResourceUserId();
  return serviceDispatchIn(hidGetServiceSession(), 102, aruid,
                           .buffer_attrs = {SfBufferAttr_HipcPointer | SfBufferAttr_In},
                           .buffers = {{ids, sizeof ids}}, .in_send_pid = true);
}

void dcr_input_init(void) {
  padConfigureInput(8, HidNpadStyleSet_NpadStandard);
  Result rc = set_supported_npad_ids();
  debugPrintf("[input] controllers allowed: players 1-8 and handheld, any style (%s)\n",
              R_SUCCEEDED(rc) ? "ok" : "hid refused it");
  if (R_FAILED(rc))
    debugPrintf("[input]   SetSupportedNpadIdType failed 0x%x: only the attached Joy-Cons will work\n",
                (unsigned)rc);
  for (int i = 0; i < NSLOTS; i++)
    padInitializeWithMask(&g_pads[i], i < 8 ? BITL(i) : BITL(HidNpadIdType_Handheld));
  hidInitializeTouchScreen();
  g_inject = (fn_inject)jni_native("com/unity3d/player/UnityPlayer", "nativeInjectEvent");
  g_thiz = jni_singleton("com/unity3d/player/UnityPlayer");
  g_ready = g_inject != NULL;
  int w, h;
  dcr_window_size(&w, &h);
  g_view_sx = (float)w / 1280.0f;
  g_view_sy = (float)h / 720.0f;
  debugPrintf("[input] %s\n", g_ready ? "ready (nativeInjectEvent)" : "nativeInjectEvent not registered");
}

static void free_payload(JObj *o) {
  free(o->p);
  o->p = NULL;
}

/* Hand one event to the engine. The engine may DeleteLocalRef its argument,
 * so it is retained across the call; JavaInput::Register queues a copy of a
 * MotionEvent (MotionEvent.obtain), whose local ref a JVM would drop when the
 * native call returns -- jni_release_obtained() does. */
static void inject(const char *cls, void *payload) {
  JObj *ev = jni_new(cls);
  ev->p = payload;
  ev->finalize = free_payload;
  jni_retain(ev);
  g_inject(g_jni_env, g_thiz, ev);
  jni_release_obtained();
  jni_release(ev);
  jni_release(ev);
}

/* ---------------------------------------------------------------- touch */
static int g_logged_touches;

static void send_motion(int action) {
  DcrMotion *m = malloc(sizeof *m);
  if (!m)
    return;
  *m = g_cur;
  m->action = action;
  m->down_time_ms = g_down_ms;
  m->event_time_ms = now_ms();
  m->source = SRC_TOUCH;
  if (g_logged_touches < 4 && ((action & 0xff) == AM_DOWN || (action & 0xff) == AM_UP)) {
    int w, h;
    tro_view_size(&w, &h);
    g_logged_touches++;
    debugPrintf("[input] touch %s at (%.0f, %.0f); view %dx%d%s\n",
                (action & 0xff) == AM_DOWN ? "down" : "up", m->x[0], m->y[0], w, h,
                g_logged_touches == 1 ? " (panel 1280x720 scaled to the view)" : "");
  }
  inject("android/view/MotionEvent", m);
}

static int find_ptr(int id) {
  for (int i = 0; i < g_cur.count; i++)
    if (g_cur.id[i] == id)
      return i;
  return -1;
}

static void ptr_down(int id, float x, float y) {
  if (g_cur.count >= DCR_MAX_POINTERS)
    return;
  int i = g_cur.count++;
  g_cur.id[i] = id;
  g_cur.x[i] = x;
  g_cur.y[i] = y;
  if (g_cur.count == 1) {
    g_down_ms = now_ms();
    send_motion(AM_DOWN);
  } else {
    send_motion(AM_POINTER_DOWN | (i << 8));
  }
}

static void ptr_up(int id) {
  int i = find_ptr(id);
  if (i < 0)
    return;
  send_motion(g_cur.count == 1 ? AM_UP : (AM_POINTER_UP | (i << 8)));
  for (int k = i; k < g_cur.count - 1; k++) {
    g_cur.id[k] = g_cur.id[k + 1];
    g_cur.x[k] = g_cur.x[k + 1];
    g_cur.y[k] = g_cur.y[k + 1];
  }
  g_cur.count--;
}

static void touch_frame(void) {
  HidTouchScreenState ts = {0};
  hidGetTouchScreenStates(&ts, 1);
  int seen[DCR_MAX_POINTERS] = {0};
  int moved = 0;
  for (int k = 0; k < ts.count && k < 8; k++) {
    int id = (int)ts.touches[k].finger_id;
    /* panel space (1280x720) -> the window (the rendering size) -> the game's
     * picture, centred in it (tro_view.c); a touch on a bar is at its edge */
    int vw;
    tro_view_size(&vw, NULL);
    float x = (float)ts.touches[k].x * g_view_sx - (float)tro_view_x(), y = (float)ts.touches[k].y * g_view_sy;
    x = x < 0.0f ? 0.0f : x > (float)(vw - 1) ? (float)(vw - 1) : x;
    int i = find_ptr(id);
    if (i < 0) {
      ptr_down(id, x, y);
      i = find_ptr(id);
    } else if (g_cur.x[i] != x || g_cur.y[i] != y) {
      g_cur.x[i] = x;
      g_cur.y[i] = y;
      moved = 1;
    }
    if (i >= 0)
      seen[i] = 1;
  }
  if (moved)
    send_motion(AM_MOVE);
  for (int i = g_cur.count - 1; i >= 0; i--)
    if (!seen[i] && g_cur.id[i] < 97) /* 97: the pointer's finger; 98: the gestures'; 99: the test script's */
      ptr_up(g_cur.id[i]);
  if (ts.count > 0)
    g_c_idle = C_IDLE_S; /* a real finger: the pointer goes */
}

/* ------------------------------------------------------------- gestures
 * Temple Run: Oz is played with swipes and one double tap (its
 * TouchInputController: TrySwipe, TryDoubleTap): up jumps, down slides,
 * left/right turn at a corner and change lane on a straight, a double tap
 * spends the power-up; the balloon is steered with the same swipes (and the
 * tilt, below). So the
 * controller makes those gestures with a finger of its own, as a player's
 * would: a swipe is down, two moves of a quarter of the view's height, up
 * (4 frames, ~66 ms); a double tap is two taps of 3 frames, 5 frames apart
 * (~180 ms in all), both from the middle of the picture. Presses queue (a quick left-left is two
 * swipes), and a gesture waits while a real finger is on the screen. */
#define G_FINGER 98
enum { G_UP, G_DOWN, G_LEFT, G_RIGHT, G_DTAP };
static u8 g_gq[8];
static int g_gq_n, g_g_step = -1, g_g_kind;

static void gesture_push(int kind) {
  if (g_gq_n < (int)sizeof g_gq)
    g_gq[g_gq_n++] = (u8)kind;
}

static void gesture_frame(void) {
  if (g_g_step < 0) {
    if (!g_gq_n || g_cur.count)
      return;
    g_g_kind = g_gq[0];
    memmove(g_gq, g_gq + 1, (size_t)--g_gq_n);
    g_g_step = 0;
  }
  int w, h;
  tro_view_size(&w, &h);
  const float cx = 0.5f * (float)w, cy = 0.55f * (float)h, d = 0.25f * (float)h;
  const int s = g_g_step++;
  if (g_g_kind == G_DTAP) {
    /* each tap held 3 frames, 5 frames apart: the game's double-tap
     * coroutine (Multitouch.TryDoubleTap) steps once a frame on Time.time,
     * within 0.25 / 0.5 s windows, and missed taps 1 frame long and 2 apart
     * (hardware 2026-11-01: only a second press of X spent the power-up) */
    if (s == 0 || s == 8)
      ptr_down(G_FINGER, cx, cy);
    else if (s == 3 || s == 11)
      ptr_up(G_FINGER);
    if (s >= 11)
      g_g_step = -1;
    return;
  }
  const float dx = g_g_kind == G_LEFT ? -d : g_g_kind == G_RIGHT ? d : 0.0f;
  const float dy = g_g_kind == G_UP ? -d : g_g_kind == G_DOWN ? d : 0.0f;
  if (s == 0) {
    ptr_down(G_FINGER, cx, cy);
  } else if (s <= 2) {
    int i = find_ptr(G_FINGER);
    if (i >= 0) {
      g_cur.x[i] = cx + dx * (float)s * 0.5f;
      g_cur.y[i] = cy + dy * (float)s * 0.5f;
      send_motion(AM_MOVE);
    }
  } else {
    ptr_up(G_FINGER);
    g_g_step = -1;
  }
}

/* The left stick as four direction "buttons", pressed past half-way along
 * its stronger axis and released under 0.3, so a held stick swipes once. */
#define STK_UP HidNpadButton_StickLUp
#define STK_DOWN HidNpadButton_StickLDown
#define STK_LEFT HidNpadButton_StickLLeft
#define STK_RIGHT HidNpadButton_StickLRight
static u64 stick_dirs(float x, float y) {
  static u64 held;
  const float ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, m = ax > ay ? ax : ay;
  if (m < 0.3f)
    held = 0;
  else if (m > 0.5f && !held)
    held = ax > ay ? (x < 0 ? STK_LEFT : STK_RIGHT) : (y > 0 ? STK_UP : STK_DOWN);
  return held;
}

/* The buttons' gestures (the player's choice of 2026-11-01): A, B, D-pad up,
 * stick up jump; D-pad down, stick down slide; D-pad left/right, stick
 * left/right, L/R turn; X, Y spend the power-up. (+ and - are BACK, ZL and
 * ZR the tilt.) */
static void gestures_from_pad(u64 down) {
  if (down & (HidNpadButton_A | HidNpadButton_B | HidNpadButton_Up | STK_UP))
    gesture_push(G_UP);
  if (down & (HidNpadButton_Down | STK_DOWN))
    gesture_push(G_DOWN);
  if (down & (HidNpadButton_Left | HidNpadButton_L | STK_LEFT))
    gesture_push(G_LEFT);
  if (down & (HidNpadButton_Right | HidNpadButton_R | STK_RIGHT))
    gesture_push(G_RIGHT);
  if (down & (HidNpadButton_X | HidNpadButton_Y))
    gesture_push(G_DTAP);
}

/* ---------------------------------------------------------------- tilt
 * The game tilts with Input.acceleration.normalized.x (TouchInput.
 * getAccelerometerForceX). ZL tilts left and ZR right: the amount ramps to
 * full in ~140 ms and back on release, as a hand would turn the phone, and
 * dcr_icall_hooks.c turns it into the accelerometer's reading. */
static float g_tilt;
float dcr_input_tilt(void) { return g_tilt; }

static void tilt_frame(u64 held) {
  float want = 0.0f;
  if (dcr_config()->tilt) {
    if (held & HidNpadButton_ZR)
      want += 1.0f;
    if (held & HidNpadButton_ZL)
      want -= 1.0f;
  }
  const float step = 0.12f;
  if (g_tilt < want)
    g_tilt = g_tilt + step > want ? want : g_tilt + step;
  else if (g_tilt > want)
    g_tilt = g_tilt - step < want ? want : g_tilt - step;
}

/* -------------------------------------------------------------- gamepad
 * The controller reaches the game only as a player's hands would: through
 * the touch screen (the gestures, the menus' pointer) and Android's BACK
 * key. dcr_sea_nx also presents an Android gamepad (keys and axes) for
 * Crossy Road's InControl; Temple Run: Oz has no gamepad code, and NGUI's
 * controller navigation (UICamera: submit on joystick button 0, cancel on
 * button 1, the axes) would act on the menus behind the pointer's back. */
#define AK_BACK 4 /* KEYCODE_BACK: Unity's Escape */

static void send_key(int action, int code) {
  DcrKey *k = calloc(1, sizeof *k);
  if (!k)
    return;
  k->action = action;
  k->key_code = code;
  k->source = DCR_SRC_GAMEPAD_KEYS;
  k->device_id = DCR_PAD_DEVICE_ID;
  k->down_time_ms = k->event_time_ms = now_ms();
  inject("android/view/KeyEvent", k);
}

/* BACK down while `held`, up when it is let go. The game's UIManagerOz.Update
 * acts on Escape's release, handing it to the screen showing: a run pauses
 * and resumes, the menus go back, the title asks whether to leave. */
static int g_back_down;
static void back_key(int held) {
  if (held && !g_back_down)
    send_key(0 /* ACTION_DOWN */, AK_BACK);
  else if (!held && g_back_down)
    send_key(1 /* ACTION_UP */, AK_BACK);
  g_back_down = held;
}

/* ---------------------------------------------------------- the pointer
 * Outside a run (tro_in_run: the menus, the pause menu, the results) the
 * controller drives a pointer, drawn by tro_cursor.c, as deadspace_nx's
 * menus do: either stick moves it, the D-pad steps it, A is a finger on the
 * screen under it for as long as it is held (a list is dragged by moving the
 * pointer with A down), and B, + or - is BACK. It shows once moved and goes
 * after 6 s left alone, or when a real finger touches the screen. */
int tro_in_run(void);                            /* dcr_icall_hooks.c */
void tro_cursor_set(int show, float x, float y); /* tro_cursor.c */

#define C_FINGER 97
#define C_SPEED 1.1f /* screen heights a second, at full deflection */
#define C_STEP 24.0f /* pixels at 720p, a D-pad press */
static float g_cx = -1.0f, g_cy;
static int g_c_down;

static void cursor_up(void) {
  if (g_c_down)
    ptr_up(C_FINGER);
  g_c_down = 0;
}

static float deadzone(float v) { return v > -0.15f && v < 0.15f ? 0.0f : v; }

static void menu_frame(u64 held, u64 down, u64 up, const float *st, float dt) {
  int w, h;
  tro_view_size(&w, &h);
  if (g_cx < 0.0f)
    g_cx = 0.5f * (float)w, g_cy = 0.5f * (float)h;
  const float step = C_STEP * (float)h / 720.0f;
  const float mx = deadzone(st[0]) + deadzone(st[2]), my = deadzone(st[1]) + deadzone(st[3]);
  float sx = 0.0f, sy = 0.0f;
  if (down & HidNpadButton_Left) sx -= step;
  if (down & HidNpadButton_Right) sx += step;
  if (down & HidNpadButton_Up) sy -= step; /* the screen's y runs down */
  if (down & HidNpadButton_Down) sy += step;
  const int moved = mx != 0.0f || my != 0.0f || sx != 0.0f || sy != 0.0f;
  if (moved) {
    g_cx += mx * C_SPEED * (float)h * dt + sx;
    g_cy += -my * C_SPEED * (float)h * dt + sy;
    g_cx = g_cx < 0.0f ? 0.0f : g_cx > (float)(w - 1) ? (float)(w - 1) : g_cx;
    g_cy = g_cy < 0.0f ? 0.0f : g_cy > (float)(h - 1) ? (float)(h - 1) : g_cy;
  }
  if (moved || (held & HidNpadButton_A))
    g_c_idle = 0.0f;
  else
    g_c_idle += dt;
  if (down & HidNpadButton_A) {
    ptr_down(C_FINGER, g_cx, g_cy);
    g_c_down = find_ptr(C_FINGER) >= 0;
  } else if (g_c_down && moved) {
    int i = find_ptr(C_FINGER);
    if (i >= 0) {
      g_cur.x[i] = g_cx;
      g_cur.y[i] = g_cy;
      send_motion(AM_MOVE);
    }
  }
  if (up & HidNpadButton_A)
    cursor_up();
  back_key((held & (HidNpadButton_B | HidNpadButton_Plus | HidNpadButton_Minus)) != 0);
}

static const char *slot_name(int i, char *buf, size_t cap) {
  if (i == 8)
    snprintf(buf, cap, "the attached Joy-Cons");
  else
    snprintf(buf, cap, "player %d", i + 1);
  return buf;
}

static const char *style_name(u32 st) {
  return (st & HidNpadStyleTag_NpadFullKey)    ? "Pro Controller"
         : (st & HidNpadStyleTag_NpadHandheld) ? "Joy-Cons, attached"
         : (st & HidNpadStyleTag_NpadJoyDual)  ? "Joy-Con pair"
         : (st & HidNpadStyleTag_NpadJoyLeft)  ? "left Joy-Con"
         : (st & HidNpadStyleTag_NpadJoyRight) ? "right Joy-Con"
                                               : "controller";
}

/* One Joy-Con alone (local multiplayer hands one to each player), held
 * sideways with its rail up, as the console's own games take it: the face
 * button at the right is A, SL / SR are L / R, its + or - is +, a click of
 * its stick is ZL, and its stick turned with it (the Labyrinth 2 and Sonic
 * Racing ports' mapping). */
static int is_single(u64 st) {
  return (st & (HidNpadStyleTag_NpadJoyLeft | HidNpadStyleTag_NpadJoyRight)) &&
         !(st & (HidNpadStyleTag_NpadHandheld | HidNpadStyleTag_NpadJoyDual | HidNpadStyleTag_NpadFullKey));
}

static u64 single_buttons(u64 st, u64 b) {
  u64 o = b & ~(HidNpadButton_A | HidNpadButton_B | HidNpadButton_X | HidNpadButton_Y | HidNpadButton_Up |
                HidNpadButton_Down | HidNpadButton_Left | HidNpadButton_Right | HidNpadButton_Minus |
                HidNpadButton_StickL | HidNpadButton_StickR);
  if (st & HidNpadStyleTag_NpadJoyLeft) { /* Down at the right, Left below, Up at the left, Right on top */
    if (b & HidNpadButton_Down) o |= HidNpadButton_A;
    if (b & HidNpadButton_Left) o |= HidNpadButton_B;
    if (b & HidNpadButton_Up) o |= HidNpadButton_Y;
    if (b & HidNpadButton_Right) o |= HidNpadButton_X;
  } else { /* X at the right, A below, B at the left, Y on top */
    if (b & HidNpadButton_X) o |= HidNpadButton_A;
    if (b & HidNpadButton_A) o |= HidNpadButton_B;
    if (b & HidNpadButton_B) o |= HidNpadButton_Y;
    if (b & HidNpadButton_Y) o |= HidNpadButton_X;
  }
  if (b & (HidNpadButton_LeftSL | HidNpadButton_RightSL)) o |= HidNpadButton_L;
  if (b & (HidNpadButton_LeftSR | HidNpadButton_RightSR)) o |= HidNpadButton_R;
  if (b & (HidNpadButton_Minus | HidNpadButton_Plus)) o |= HidNpadButton_Plus;
  if (b & (HidNpadButton_StickL | HidNpadButton_StickR)) o |= HidNpadButton_ZL;
  return o;
}

/* a controller's buttons and sticks as its player holds it (sticks -1..1, y up) */
static u64 g_ts_held_p[8]; /* the test script's presses for players 2-8 (index 1-7) */
static int g_ts_frames_p[8];
/* Buttons still held from a system screen (the A that picked a profile): the
 * game sees them only once they have been let go, not as a fresh press on the
 * button that happens to be focused when the screen closes. */
static u64 g_mute[NSLOTS];
static u8 g_mute_arm[NSLOTS];
void dcr_input_mute_held(void) {
  for (int i = 0; i < NSLOTS; i++)
    g_mute_arm[i] = 1;
}
static u64 slot_read(int i, float *st4) {
  PadState *pad = &g_pads[i];
  const u64 style = padGetStyleSet(pad);
  u64 b = padGetButtons(pad);
  const int single = is_single(style);
  if (single)
    b = single_buttons(style, b);
  if (g_mute_arm[i]) {
    g_mute[i] = b;
    g_mute_arm[i] = 0;
  }
  if (g_mute[i]) {
    g_mute[i] &= b;
    b &= ~g_mute[i];
  }
  const int right_alone = single && (style & HidNpadStyleTag_NpadJoyRight);
  HidAnalogStickState l = padGetStickPos(pad, right_alone ? 1 : 0), r = padGetStickPos(pad, 1);
  float lx = (float)l.x / (float)JOYSTICK_MAX, ly = (float)l.y / (float)JOYSTICK_MAX;
  float rx = single ? 0.0f : (float)r.x / (float)JOYSTICK_MAX, ry = single ? 0.0f : (float)r.y / (float)JOYSTICK_MAX;
  if (single) {
    const float cx = lx, cy = ly;
    if (style & HidNpadStyleTag_NpadJoyLeft)
      lx = -cy, ly = cx;
    else
      lx = cy, ly = -cx;
  }
  if (st4)
    st4[0] = lx, st4[1] = ly, st4[2] = rx, st4[3] = ry;
  if (i >= 1 && i < 8)
    b |= g_ts_held_p[i];
  return b;
}

/* a scripted player (2-8) stays plugged in once the script has pressed its buttons */
static u8 g_ts_seen_p[8];
static int ts_player_seen(int slot) {
  if (slot >= 1 && slot < 8 && g_ts_held_p[slot])
    g_ts_seen_p[slot] = 1;
  return slot >= 1 && slot < 8 && g_ts_seen_p[slot];
}

/* -1: the usual choice below; else the slot that drives the game's pad */
static int g_game_slot = -1;
void dcr_input_set_game_slot(int slot) {
  if (slot != g_game_slot)
    debugPrintf("[input] the game's own pad now follows %s\n", slot < 0 ? "the usual order" : slot == 8 ? "the attached Joy-Cons" : "one player");
  g_game_slot = slot < -1 || slot >= NSLOTS ? -1 : slot;
}

/* For the port's C# (dcr_mod.c): a slot's style set (0 = none), buttons and
 * sticks as held. Slot 0 includes the test script's player-1 presses. */
int dcr_input_slot(int slot, uint64_t *buttons, float *sticks) {
  if (slot < 0 || slot >= NSLOTS) {
    *buttons = 0;
    return 0;
  }
  const u64 style = padGetStyleSet(&g_pads[slot]);
  *buttons = slot_read(slot, sticks) | (slot == 0 ? g_ts_held : 0);
  int st = (int)(style & 0x7fffffff);
  if (!st && ((slot == 0 && g_ts_held) || ts_player_seen(slot)))
    st = HidNpadStyleTag_NpadFullKey; /* the test script's player */
  return st;
}

/* The Switch's controller screen for min..max players, one Joy-Con each
 * allowed (held sideways: the hold type must be set BEFORE the applet, or it
 * fails at once in handheld mode -- the Sonic Racing port on hardware).
 * Blocking; returns the number of players connected after it, or -1. */
static int g_ts_n; /* test script steps (below) */
int dcr_input_controller_applet(int min, int max) {
  if (g_ts_n) /* a scripted run (emulator): the script's players, no applet */
    return max;
  hidSetNpadJoyHoldType(HidNpadJoyHoldType_Horizontal);
  HidLaControllerSupportArg arg;
  hidLaCreateControllerSupportArg(&arg);
  arg.hdr.player_count_min = (s8)min;
  arg.hdr.player_count_max = (s8)max;
  arg.hdr.enable_permit_joy_dual = 1;
  arg.hdr.enable_single_mode = 0;
  arg.hdr.enable_identification_color = 1;
  static const HidLaControllerSupportArgColor col[4] = {
      {0x2e, 0x9b, 0xe8, 0xff}, {0xe8, 0x4a, 0x3a, 0xff}, {0x5c, 0xc8, 0x3c, 0xff}, {0xf0, 0xc0, 0x20, 0xff}};
  for (int i = 0; i < 4; i++)
    arg.identification_color[i] = col[i];
  HidLaControllerSupportResultInfo info;
  memset(&info, 0, sizeof info);
  const u64 t0 = armGetSystemTick();
  void dcr_applet_busy(int on); /* watchdog.c */
  dcr_applet_busy(1);
  const Result rc = hidLaShowControllerSupport(&info, &arg);
  dcr_applet_busy(0);
  dcr_input_mute_held();
  for (int i = 0; i < NSLOTS; i++)
    padUpdate(&g_pads[i]);
  int n = 0;
  for (int i = 0; i < 8; i++)
    n += padIsConnected(&g_pads[i]);
  debugPrintf("[input] the controller screen (%d-%d players): 0x%x, %d player(s), %d controllers now, after %llu ms\n",
              min, max, rc, info.player_count, n,
              (unsigned long long)(armTicksToNs(armGetSystemTick() - t0) / 1000000ull));
  return R_SUCCEEDED(rc) ? n : -1;
}

/* HD rumble on one slot for ms milliseconds (stopped by dcr_input_frame). */
static HidVibrationDeviceHandle g_vib[NSLOTS][2];
static s8 g_vib_ok[NSLOTS];
static u32 g_vib_style[NSLOTS];
static u64 g_vib_until[NSLOTS];
static void vib_send(int slot, float amp) {
  HidVibrationValue v = {.amp_low = amp, .freq_low = 160.0f, .amp_high = amp * 0.7f, .freq_high = 320.0f};
  HidVibrationValue vv[2] = {v, v};
  hidSendVibrationValues(g_vib[slot], vv, is_single(g_vib_style[slot]) ? 1 : 2);
}
void dcr_input_rumble(int slot, float amp, int ms) {
  if (slot < 0 || slot >= NSLOTS)
    return;
  const u32 style = (u32)padGetStyleSet(&g_pads[slot]);
  if (!style)
    return;
  if (style != g_vib_style[slot]) {
    static const u32 tags[] = {HidNpadStyleTag_NpadHandheld, HidNpadStyleTag_NpadFullKey, HidNpadStyleTag_NpadJoyDual,
                               HidNpadStyleTag_NpadJoyLeft, HidNpadStyleTag_NpadJoyRight};
    u32 tag = 0;
    for (unsigned k = 0; k < sizeof tags / sizeof tags[0] && !tag; k++)
      if (style & tags[k])
        tag = tags[k];
    g_vib_style[slot] = style;
    g_vib_ok[slot] = tag && R_SUCCEEDED(hidInitializeVibrationDevices(g_vib[slot], is_single(style) ? 1 : 2,
                                                                      slot == 8 ? HidNpadIdType_Handheld : (HidNpadIdType)slot, tag))
                         ? 1 : -1;
  }
  if (g_vib_ok[slot] < 0)
    return;
  vib_send(slot, amp < 0 ? 0 : amp > 1 ? 1 : amp);
  g_vib_until[slot] = armGetSystemTick() + armNsToTicks((u64)(ms > 2000 ? 2000 : ms) * 1000000ull);
}

static void rumble_frame(void) {
  const u64 now = armGetSystemTick();
  for (int i = 0; i < NSLOTS; i++)
    if (g_vib_until[i] && now >= g_vib_until[i]) {
      g_vib_until[i] = 0;
      if (g_vib_ok[i] > 0)
        vib_send(i, 0.0f);
    }
}

/* The slot in control: player 1, the attached Joy-Cons, then players 2-8. */
static int pick_active(void) {
  static const int order[NSLOTS] = {0, 8, 1, 2, 3, 4, 5, 6, 7};
  if (g_game_slot >= 0)
    return padIsConnected(&g_pads[g_game_slot]) || (g_game_slot == 0 && g_ts_held) ? g_game_slot : -1;
  for (int k = 0; k < NSLOTS; k++)
    if (padIsConnected(&g_pads[order[k]]))
      return order[k];
  return -1;
}

/* Which controllers are connected, and who is playing, when that changes. */
static void log_controllers(int active) {
  static int seen_active = -2;
  static u32 seen_connected = ~0u;
  u32 connected = 0;
  for (int i = 0; i < NSLOTS; i++)
    if (padIsConnected(&g_pads[i]))
      connected |= 1u << i;
  if (active == seen_active && connected == seen_connected)
    return;
  seen_active = active;
  seen_connected = connected;
  char list[200] = "", nm[32];
  size_t o = 0;
  for (int i = 0; i < NSLOTS && o < sizeof list; i++)
    if (connected & (1u << i)) {
      int k = snprintf(list + o, sizeof list - o, "%s%s (%s)", o ? ", " : "", slot_name(i, nm, sizeof nm),
                       style_name(padGetStyleSet(&g_pads[i])));
      o += k > 0 ? (size_t)k : 0;
    }
  debugPrintf("[input] controllers: %s; playing: %s\n", connected ? list : "none",
              active < 0 ? "nobody" : slot_name(active, nm, sizeof nm));
}

static void pad_frame(void) {
  for (int i = 0; i < NSLOTS; i++)
    padUpdate(&g_pads[i]);
  int active = pick_active();
  log_controllers(active);
  PadState *pad = active >= 0 ? &g_pads[active] : NULL;
  float st4[4] = {0};
  u64 held = (pad ? slot_read(active, st4) : 0) | g_ts_held; /* + the test script's */
  /* the stick's directions are worked out here (a sideways Joy-Con's stick
   * is turned with it by slot_read), not taken from hid */
  held = (held & ~(u64)(STK_UP | STK_DOWN | STK_LEFT | STK_RIGHT)) | stick_dirs(st4[0], st4[1]);
  /* against what the game last saw: a change of controller releases the old
   * one's buttons and presses the new one's */
  u64 down = held & ~g_held_sent;
  u64 up = g_held_sent & ~held;
  g_held_sent = held;

  static u64 last_tick;
  const u64 tick = armGetSystemTick();
  float dt = last_tick ? (float)armTicksToNs(tick - last_tick) * 1e-9f : 1.0f / 60.0f;
  dt = dt < 0.001f ? 0.001f : dt > 0.05f ? 0.05f : dt; /* a loading frame does not fling the pointer */
  last_tick = tick;

  /* a run or a menu (tro_in_run); on the change, what the other side held
   * is let go, and a button held across it does nothing new */
  const int run = tro_in_run();
  static int was_run = -1;
  if (run != was_run) {
    cursor_up();
    back_key(0);
    if (was_run >= 0)
      debugPrintf("[input] %s\n", run ? "a run: the game's gestures" : "a menu: the pointer");
    was_run = run;
    down = up = 0;
  }

  /* a capture stalls the game ~4 s on hardware (a 1280x720 BMP to the card):
   * only on request, [debug] capture_with_minus */
  if ((down & HidNpadButton_Minus) && dcr_config()->capture_minus)
    dcr_gl_request_capture();

  if (run) {
    if (dcr_config()->gestures)
      gestures_from_pad(down);
    tilt_frame(held);
    back_key((held & (HidNpadButton_Plus | HidNpadButton_Minus)) != 0);
  } else {
    tilt_frame(0);
    menu_frame(held, down, up, st4, dt);
  }
  tro_cursor_set(!run && g_c_idle < C_IDLE_S, g_cx, g_cy);
}

/* ------------------------------------------------------------ test script
 * A test aid for runs without hands (an emulator): <root>/test_script.txt,
 * one step a line, times in seconds since the first frame:
 *   <t> tap <x> <y>      touch down now, up 3 frames later (x, y in
 *                        thousandths of the screen)
 *   <t> press <button>   a b x y l r zl zr plus minus up down left right: held
 *                        for 3 frames
 *   <t> cap              save the next frame (capture-NNN.bmp)
 *   <t> quit             leave the frame loop
 * Absent file (every normal launch): nothing happens. */
extern volatile int g_dcr_quit_requested;
const char *dcr_game_root(void);
#define TS_MAX 512
static struct { float t; char op; float x, y; u64 btn; int done; } g_ts[TS_MAX];
static int g_ts_n, g_ts_tap_frames, g_ts_btn_frames;
static int64_t g_ts_t0;

static u64 ts_button(const char *n) {
  static const struct { const char *n; u64 b; } k[] = {
      {"a", HidNpadButton_A}, {"b", HidNpadButton_B}, {"x", HidNpadButton_X}, {"y", HidNpadButton_Y},
      {"l", HidNpadButton_L}, {"r", HidNpadButton_R}, {"zl", HidNpadButton_ZL}, {"zr", HidNpadButton_ZR},
      {"plus", HidNpadButton_Plus},
      {"minus", HidNpadButton_Minus}, {"up", HidNpadButton_Up}, {"down", HidNpadButton_Down},
      {"left", HidNpadButton_Left}, {"right", HidNpadButton_Right}};
  for (unsigned i = 0; i < sizeof k / sizeof k[0]; i++)
    if (!strcmp(n, k[i].n))
      return k[i].b;
  return 0;
}

static void ts_load(void) {
  char path[300], line[128];
  snprintf(path, sizeof path, "%s/test_script.txt", dcr_game_root());
  FILE *f = fopen(path, "r");
  if (!f)
    return;
  while (g_ts_n < TS_MAX && fgets(line, sizeof line, f)) {
    float t, x = 0, y = 0;
    char op[16] = "", arg[16] = "";
    if (line[0] == '#' || sscanf(line, "%f %15s", &t, op) < 2)
      continue;
    g_ts[g_ts_n].t = t;
    if (!strcmp(op, "tap") && sscanf(line, "%*f %*s %f %f", &x, &y) == 2) {
      g_ts[g_ts_n].op = 't', g_ts[g_ts_n].x = x, g_ts[g_ts_n].y = y;
    } else if (!strcmp(op, "press") && sscanf(line, "%*f %*s %15s", arg) == 1 && ts_button(arg)) {
      char who[8] = "";
      int pl = 1;
      if (sscanf(line, "%*f %*s %*s %7s", who) == 1 && who[0] == 'p')
        pl = atoi(who + 1);
      g_ts[g_ts_n].op = 'p', g_ts[g_ts_n].btn = ts_button(arg);
      g_ts[g_ts_n].x = (float)(pl < 1 || pl > 8 ? 1 : pl);
    } else if (!strcmp(op, "cap")) {
      g_ts[g_ts_n].op = 'c';
    } else if (!strcmp(op, "quit")) {
      g_ts[g_ts_n].op = 'q';
    } else {
      continue;
    }
    g_ts_n++;
  }
  fclose(f);
  debugPrintf("[test] test_script.txt: %d steps\n", g_ts_n);
}

static void ts_frame(void) {
  if (!g_ts_n)
    return;
  if (!g_ts_t0)
    g_ts_t0 = now_ms();
  const float t = (float)(now_ms() - g_ts_t0) / 1000.0f;
  if (g_ts_tap_frames && --g_ts_tap_frames == 0)
    ptr_up(99);
  if (g_ts_btn_frames && --g_ts_btn_frames == 0)
    g_ts_held = 0;
  for (int p = 1; p < 8; p++) /* each scripted player's press ends on its own */
    if (g_ts_frames_p[p] && --g_ts_frames_p[p] == 0)
      g_ts_held_p[p] = 0;
  for (int i = 0; i < g_ts_n; i++) {
    if (g_ts[i].done || g_ts[i].t > t)
      continue;
    g_ts[i].done = 1;
    int w, h;
    tro_view_size(&w, &h);
    switch (g_ts[i].op) {
    case 't':
      if (!g_ts_tap_frames) {
        ptr_down(99, g_ts[i].x * (float)w / 1000.0f, g_ts[i].y * (float)h / 1000.0f);
        g_ts_tap_frames = 3;
      }
      break;
    case 'p':
      if (g_ts[i].x > 1.5f) { /* presses due in the same frame add up */
        g_ts_held_p[(int)g_ts[i].x - 1] |= g_ts[i].btn;
        g_ts_frames_p[(int)g_ts[i].x - 1] = 3;
      } else {
        g_ts_held |= g_ts[i].btn;
        g_ts_btn_frames = 3;
      }
      break;
    case 'c':
      dcr_gl_request_capture();
      break;
    default:
      g_dcr_quit_requested = 1;
      break;
    }
    debugPrintf("[test] %.1f s: step %d (%c)\n", t, i, g_ts[i].op);
  }
}

void dcr_input_frame(void) {
  if (!g_ready)
    return;
  static int loaded;
  if (!loaded++)
    ts_load();
  ts_frame();
  touch_frame();
  pad_frame();
  gesture_frame();
  rumble_frame();
}
