# templerunoz_nx

**Temple Run: Oz for Nintendo Switch** — a port of **version 1.7.0** of the
32-bit Android game, built on the
[android32](https://github.com/aks796/android32) runtime.

The port is a wrapper: it loads the game's own code from your APK and gives
it what it expects from Android. **No game files are included.** You need
your own copy of the game.

> **Status: work in progress.** The first builds are for testing on
> hardware; the game is not playable yet.

## What you need

- A Switch with Atmosphère and [sphaira](https://github.com/ITotalJustice/sphaira)
- Your own APK of **Temple Run: Oz 1.7.0** (`com.disney.TempleRunOz.goo`,
  versionCode 78, the `armeabi-v7a` build). The port is made for this version
  only.

## Installing

1. Copy `templerunoz_nx.nro` to `sd:/switch/templerunoz_nx/`.
2. Copy your APK into the same folder (any file name ending in `.apk`).
3. In sphaira: **Homebrew › Temple Run: Oz › Install Forwarder**.
4. Start the new icon on the HOME menu. The first start unpacks the game's
   libraries from the APK and rewrites it uncompressed, which takes a while.

To update, replace the NRO in the folder and start the icon: the port
updates itself.

To remove it, delete `sd:/switch/templerunoz_nx/` and the folder under
`atmosphere/contents/` named in `title_id.txt`.

## Controls

The controller makes the game's own swipes and double tap:

| Switch | Game |
| --- | --- |
| A, B, D-pad up, left stick up | jump (swipe up) |
| D-pad down, left stick down | slide (swipe down) |
| D-pad left/right, left stick left/right, L / R | turn, change lane, steer the balloon (swipe left/right) |
| X, Y | power-up (double tap) |
| ZL / ZR | tilt left / right (coins at the side of the path, the balloon) |
| + / − | pause and resume; back in the menus (Android's Back button) |
| Touch screen | as on a phone (handheld) |

In `config.ini`, `buttons_make_swipes = false` leaves touch only and
`tilt_with_zl_zr = false` turns the tilt off.

## Settings

`sd:/switch/templerunoz_nx/config.ini` is written on the first start. Each
option is explained in the file.

## Reporting a problem

Send `debug.log` and, after a crash, `crash.log` from
`sd:/switch/templerunoz_nx/`.

## Building

GitHub Actions builds every push (`.github/workflows/build.yml`): the NSP,
the launcher NRO and an SD card layout, as artifacts. Locally, with Docker:
`./build.sh`, then `launcher/build.sh` (see `runtime/README.md`).

## Credits

- [android32](https://github.com/aks796/android32) by aks796: the runtime.
- The Unity/Mono part of the wrapper comes from aks796's
  [dcr_sea_nx](https://github.com/aks796/dcr_sea_nx) (Disney Crossy Road).
- libnx (switchbrew), libnx32 and mesa32, Mesa.

Temple Run: Oz is © Disney and Imangi Studios. This project is not
affiliated with them.
