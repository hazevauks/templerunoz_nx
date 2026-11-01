/* ndk_input.c -- the NativeActivity input API Unity 5.3 links against, and a
 * few libc imports the runtime's table lacks.
 *
 * Unity 5.3's libmain carries a NativeActivity (ANativeActivity_onCreate)
 * that reads input from an AInputQueue, and libunity can read a native
 * AMotionEvent. Neither is used here: the APK's activity is a
 * UnityPlayerActivity (com.disney.troz.TempleRunOzActivity extends it), whose
 * input is UnityPlayer.nativeInjectEvent(InputEvent), read back through the
 * Java getters (dcr_input.c, jni_android.c). These only have to bind. If one
 * is ever called, the log says so once, and it answers "no event": an empty
 * queue, zero pointers, no window buffer to lock. MIT.
 */
#include <math.h>
#include <stdint.h>

#include "util.h"

static void once(const char *what) {
  static int n;
  if (n++ < 8)
    debugPrintf("[ndk] %s called: the NativeActivity input path is not served (returns nothing)\n", what);
}

/* ------------------------------------------------------------- AInputQueue */
void b_AInputQueue_attachLooper(void *q, void *looper, int ident, void *cb, void *data) { once("AInputQueue_attachLooper"); }
void b_AInputQueue_detachLooper(void *q) {}
int32_t b_AInputQueue_getEvent(void *q, void **out) {
  once("AInputQueue_getEvent");
  if (out)
    *out = NULL;
  return -1;
}
void b_AInputQueue_finishEvent(void *q, void *e, int handled) {}
int32_t b_AInputQueue_preDispatchEvent(void *q, void *e) { return 0; }

/* ------------------------------------------------------------- AInputEvent */
int32_t b_AInputEvent_getSource(const void *e) {
  once("AInputEvent_getSource");
  return 0;
}

/* ------------------------------------------------------------ AMotionEvent */
int32_t b_AMotionEvent_getAction(const void *e) {
  once("AMotionEvent_getAction");
  return 0;
}

int32_t b_AMotionEvent_getFlags(const void *e) {
  once("AMotionEvent_getFlags");
  return 0;
}

int32_t b_AMotionEvent_getMetaState(const void *e) {
  once("AMotionEvent_getMetaState");
  return 0;
}

int32_t b_AMotionEvent_getEdgeFlags(const void *e) {
  once("AMotionEvent_getEdgeFlags");
  return 0;
}

int64_t b_AMotionEvent_getDownTime(const void *e) {
  once("AMotionEvent_getDownTime");
  return 0;
}

int64_t b_AMotionEvent_getEventTime(const void *e) {
  once("AMotionEvent_getEventTime");
  return 0;
}

float b_AMotionEvent_getXPrecision(const void *e) {
  once("AMotionEvent_getXPrecision");
  return 0.0f;
}

float b_AMotionEvent_getYPrecision(const void *e) {
  once("AMotionEvent_getYPrecision");
  return 0.0f;
}

float b_AMotionEvent_getX(const void *e, size_t i) {
  once("AMotionEvent_getX");
  return 0.0f;
}

float b_AMotionEvent_getY(const void *e, size_t i) {
  once("AMotionEvent_getY");
  return 0.0f;
}

float b_AMotionEvent_getPressure(const void *e, size_t i) {
  once("AMotionEvent_getPressure");
  return 0.0f;
}

float b_AMotionEvent_getSize(const void *e, size_t i) {
  once("AMotionEvent_getSize");
  return 0.0f;
}

float b_AMotionEvent_getToolMajor(const void *e, size_t i) {
  once("AMotionEvent_getToolMajor");
  return 0.0f;
}

float b_AMotionEvent_getToolMinor(const void *e, size_t i) {
  once("AMotionEvent_getToolMinor");
  return 0.0f;
}

float b_AMotionEvent_getTouchMajor(const void *e, size_t i) {
  once("AMotionEvent_getTouchMajor");
  return 0.0f;
}

float b_AMotionEvent_getTouchMinor(const void *e, size_t i) {
  once("AMotionEvent_getTouchMinor");
  return 0.0f;
}

float b_AMotionEvent_getOrientation(const void *e, size_t i) {
  once("AMotionEvent_getOrientation");
  return 0.0f;
}

float b_AMotionEvent_getHistoricalX(const void *e, size_t i, size_t h) {
  once("AMotionEvent_getHistoricalX");
  return 0.0f;
}

float b_AMotionEvent_getHistoricalY(const void *e, size_t i, size_t h) {
  once("AMotionEvent_getHistoricalY");
  return 0.0f;
}

float b_AMotionEvent_getHistoricalPressure(const void *e, size_t i, size_t h) {
  once("AMotionEvent_getHistoricalPressure");
  return 0.0f;
}

float b_AMotionEvent_getHistoricalSize(const void *e, size_t i, size_t h) {
  once("AMotionEvent_getHistoricalSize");
  return 0.0f;
}

size_t b_AMotionEvent_getPointerCount(const void *e) {
  once("AMotionEvent_getPointerCount");
  return 0;
}
int32_t b_AMotionEvent_getPointerId(const void *e, size_t i) {
  once("AMotionEvent_getPointerId");
  return 0;
}
size_t b_AMotionEvent_getHistorySize(const void *e) {
  once("AMotionEvent_getHistorySize");
  return 0;
}
int64_t b_AMotionEvent_getHistoricalEventTime(const void *e, size_t h) {
  once("AMotionEvent_getHistoricalEventTime");
  return 0;
}

/* ----------------------------------------------------------- ANativeWindow */
/* Software drawing into the window (Unity's splash fallback): there is no
 * CPU-mapped window buffer here, and the caller checks for the failure. */
int32_t b_ANativeWindow_lock(void *w, void *buffer, void *dirty) {
  once("ANativeWindow_lock");
  return -1;
}
int32_t b_ANativeWindow_unlockAndPost(void *w) { return -1; }

/* -------------------------------------------------------------------- libc */
/* bionic's isnan(double) is a function; newlib's is a macro. */
int b_isnan(double x) { return isnan(x); }

/* Unity sets SCHED_OTHER/SCHED_FIFO on its worker threads' attributes; the
 * runtime's pthread shim takes priorities from its own table. */
int b_pthread_attr_setschedpolicy(void *attr, int policy) { return 0; }
