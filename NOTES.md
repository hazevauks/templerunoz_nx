# templerunoz_nx — port notes

A port of **Temple Run: Oz 1.7.0** (com.disney.TempleRunOz.goo, versionCode
78, armeabi-v7a) to the Nintendo Switch on the
[android32](https://github.com/aks796/android32) runtime (a submodule at
`runtime/`).

State: **first build, not yet run on hardware.** Built in GitHub Actions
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
   - [ ] First hardware run: `debug.log` / `crash.log`
   - [ ] The game's Java calls (the log's "unhandled" list)
   - [ ] Graphics: **portrait** rendering (an off-screen portrait framebuffer,
         pillarboxed on the landscape screen; a vertical "TATE" option)
   - [ ] Audio (FMOD's Java output → audout)
   - [ ] Saves (PlayerPrefs = SharedPreferences, `dcr_prefs.c`)
2. **Controls**: swipes (turn, jump, slide) and tilt from the buttons and sticks
3. **Features**

## Testing

Copy `templerunoz_nx_sd` (the CI artifact) to the SD card's root and the APK
into `sd:/switch/templerunoz_nx/`. The logs to send are `debug.log` and
`crash.log` from that folder. They carry the console's install id: they are
git-ignored and not to be committed.
