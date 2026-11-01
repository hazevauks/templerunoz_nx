# templerunoz_nx — port notes

A port of **Temple Run: Oz 1.7.0** (com.disney.TempleRunOz.goo, versionCode
78, armeabi-v7a) to the Nintendo Switch on the
[android32](https://github.com/aks796/android32) runtime (a submodule at
`runtime/`).

State: **boots on hardware** to the title and the menus at 60 fps, with
sound (first run 2026-11-01). Built in GitHub Actions
(`.github/workflows/build.yml`).

## The game

| | |
| --- | --- |
| Engine | Unity **5.3.5f1**, Mono backend (`libmain.so`, `libunity.so` 17 MB, `libmono.so` 3.6 MB) |
| ABIs in the APK | `armeabi-v7a` and `x86` (no `arm64-v8a`: this is the 32-bit route) |
| Activity | `com.disney.troz.TempleRunOzActivity` extends `UnityPlayerActivity` (not the NativeActivity) |
| Orientation | **portrait** (`screenOrientation=1`) |
| `DT_NEEDED` | libunity: libmain, libmono, libc, libm, libandroid, libdl, liblog, libGLESv2, libstdc++, libz, libEGL |
| Imports | 456 over the three modules; all bound (`tools/imports.cfg` + `source/ndk_input.c`) |
| Data | `assets/bin/Data` inside the APK; 1500 of its 1586 entries are deflated, so the first start rewrites the APK stored (`dcr_setup_plan.c`) |
| Audio | FMOD inside libunity; its Java output (`fmodGetInfo` / `fmodProcess` registered), as in dcr_sea_nx |
| Java plugins | Prime31 (billing, Facebook), Tapjoy, MoPub, AdColony, Millennial, AdMob, comScore, HockeyApp, DMO Analytics, Amazon IAP, Unity Ads: all reached through JNI from C#; unhandled calls are logged |

### Unity 5.3 against dcr_sea_nx's 5.6

The Unity/Mono part of the wrapper is dcr_sea_nx's (Unity 5.6.4f1, the
closest port). What 5.3.5f1 does differently, read out of this game's own
libraries:

- **Natives**: the same `UnityPlayer` natives with the same signatures for
  everything the lifecycle uses (`initJni`, `nativeFile`, `nativeInitWWW`,
  `nativeInitWebRequest`, `nativeRecreateGfxState`, `nativeRender`,
  `nativeResume`, `nativePause`, `nativeFocusChanged`, `nativeDone`,
  `nativeInjectEvent`), plus `nativeAddVSyncTime(J)`. libmain's
  `NativeLoader.load` dlopens libmono and libunity.
- **Input**: `nativeInjectEvent(InputEvent)` reads the event back through
  the Java getters (`getX`, `getPointerCount`, `getAxisValue`, ...), as 5.6.
  The NDK `AMotionEvent_*` / `AInputQueue_*` imports belong to the
  NativeActivity path and are stubs here (`source/ndk_input.c`).
- **Icalls**: libunity imports `mono_add_internal_call` directly (5.6 looks it
  up with dlsym). Both reach `port_import_interpose`, so the by-name wrappers
  of `dcr_icall_hooks.c` work unchanged.
- **Time**: each icall is registered by its own call (`ldr r0/r1` GOT-relative
  + `bl`), not from a name array; the TimeManager layout differs (times are
  doubles at +0x58/+0xa8/+0xb0, deltaTime +0x68, fixedDeltaTime +0x28,
  timeScale +0xbc, frameCount +0x7c) and there is no
  `maximumParticleDeltaTime`. `tools/offsets/derive_offsets.py` handles both
  shapes and checks every field.
- **Frame pacing**: no Choreographer VSYNC wait (5.6's `WaitVSync`), so no
  pump and no patch: the engine paces itself on `eglSwapBuffers`.
- **Mono**: the same Mono fork: the cache-flush SVC, the Boehm GC
  suspend/restart signals (30/24) and the `GC_thread` fields (+0xc, +0x10,
  +0x14) derive exactly as in dcr_sea_nx.

## Layout

| Part | What it is |
| --- | --- |
| `source/` | The wrapper: a 32-bit (AArch32) Horizon program. The `dcr_*`, `jni_*`, `jit_*`, `mono_rt.c` and `arm_store_emu.*` files are dcr_sea_nx's Unity/Mono core, kept under their names so its fixes can be brought over; what changed for this game is said at the top of each file. |
| `source/dcr_offsets.h` | Generated: `python3 tools/offsets/derive_offsets.py <apk>/lib/armeabi-v7a -o source/dcr_offsets.h`. Every RVA carries a 4-word guard; a mismatch is logged and skipped, never written. |
| `source/imports.c` | Generated at every build from `tools/imports_needed.txt` (symbol names only): `python3 runtime/tools/gen_imports.py`. |
| `launcher/` | The 64-bit NRO that installs the 32-bit program for a sphaira forwarder's icon. |
| `tools/` | Host scripts: offsets and imports. |

Left out of dcr_sea_nx: its C# mod and IL patches, the DuckTales pack,
local multiplayer, Switch profiles, the FMOD voice/rate patches and the
Choreographer VSYNC pump.

## Roadmap

1. **Raw port**
   - [x] APK checked: armeabi-v7a only for ARM, Unity 5.3.5f1 / Mono, no anti-cheat
   - [x] Libraries load and every import binds (on paper: 0 missing)
   - [x] Offsets for Unity 5.3.5f1 / this libmono
   - [x] Builds in GitHub Actions
   - [x] First hardware run: title and menus at 60 fps; FMOD 24 kHz → audout 48 kHz
   - [x] The game's Java calls: the bundle version (a null one broke PLAY),
         Tapjoy's instance; the rest are ads/analytics no-ops
   - [x] Graphics: landscape draws without stretching, but the results
         screen's objectives panel (meant to wait off-screen) shows at the
         left (hardware 2026-11-01)
   - [ ] **Portrait picture** (`tro_view.c`, `tro_gl.c`): the game is told
         its window is 9:16 at full height (ANativeWindow, EGL, Java); its
         default-framebuffer viewport/scissor/blits/reads are moved to the
         middle and the bars painted black. `[display] aspect` 9:16 / 3:4 /
         16:9. To confirm on hardware; a vertical (TATE) mode would need an
         off-screen buffer and a rotated blit
   - [ ] Shadow shaders: they are ESSL **1.00** with `GL_EXT_shadow_samplers`
         enabled, and Mesa 20.1 rejects `shadow2DProjEXT` all the same (the
         first fix assumed ESSL 3.00 and never applied). Now
         `shadow2DProjEXT(s,c)` → `shadow2DEXT(s, c.xyz/c.w)`, and a shader
         that still fails is compiled again "lit" (shadow 1.0). The log says
         which per shader
   - [ ] Saves (PlayerPrefs = SharedPreferences, `dcr_prefs.c`): loaded on
         the second run (17 entries); a full run to confirm
2. **Controls**: the buttons make the game's own gestures (`dcr_input.c`,
   "gestures"): a synthetic finger swipes up/down/left/right or double-taps
   from the middle of the picture.
   - [x] Swipes from A/B/X/Y, D-pad, left stick, L/R: work on hardware (2026-11-01)
   - [x] The double tap (X/Y) worked only on a second press: taps 1 frame
         long and 2 apart are too quick for `Multitouch.TryDoubleTap` (a
         coroutine on `Time.time`, 0.25/0.5 s windows). Now 3-frame taps 5
         frames apart — to confirm with one press
   - [x] + / −: Android BACK (Unity's Escape). `UIManagerOz.Update` hands
         Escape's release to the screen showing: `UIInGameViewControllerOz`
         pauses/unpauses, menus go back, the title asks "leave game?"
   - [x] ZL / ZR tilt: the game reads `Input.acceleration.normalized.x`
         (`TouchInput.getAccelerometerForceX`); `dcr_icall_hooks.c` wraps
         `Input::INTERNAL_get_acceleration` and reports a phone turned up to
         30° (ramp ~140 ms)
   - [ ] **Menus' pointer** (`tro_cursor.c`, from deadspace_nx's idea):
         outside a run the sticks/D-pad move a pointer, A touches under it,
         B/+/− are BACK. "In a run" = the accelerometer icall was read in the
         last 3 frames (`GameInput.update` reads it first thing, and only
         `GameController.HandleControls` calls it, only while a run goes).
         The Android-gamepad events of dcr_sea_nx are gone (NGUI's controller
         navigation would act behind the pointer's back). Drawn with its own
         GLES 3 program (gl_blit.c is GLES 1)
4. **Ads**: `[game] ad_rewards`, on by default (config format 2 turns the
   old `false` default on).
   `tro_ads.c` answers MoPub's `isRewardedVideoReady` with yes and
   `showRewardedVideo` with `UnitySendMessage("MCAdsManager", ...)`:
   `onRewardedVideoClosed` (music back) then `onRewardedVideoCompleted`
   (the continue; it unregisters the handlers, hence that order). Only the
   continue after a fall has a rewarded video in 1.7.0
3. **Features**

### Hardware run 1 (2026-11-01)

- Setup rewrote the APK stored (1726 entries, 178 MB), then unpacked the
  three libraries; every self-test passed (JIT, signals, scheduler, audio,
  condvars, files).
- 17/17 offsets guarded and live; Mono's GC bridge stopped the world 20 times
  in the first 20 s (longest 25 ms).
- 1594 GL errors, all from shadow shaders (`shadow2DProjEXT` then the
  `mix()`/`clamp()` errors on its result).
- PLAY threw FormatException (null `getBundleVersion()`).
- Minus saved three 1280x720 BMPs, 4 s each: now `[debug] capture_with_minus`.
- A small black box with a green border and "--" sits in the top-left
  corner: it is the game's (nothing of the port draws there); to identify.

## Testing

Copy `templerunoz_nx_sd` (the CI artifact) to the SD card's root and the APK
into `sd:/switch/templerunoz_nx/`. The logs to send are `debug.log` and
`crash.log` from that folder. They carry the console's install id: they are
git-ignored and not to be committed.
