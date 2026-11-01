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

In a run, the controller makes the game's own swipes and double tap:

| Switch | Game |
| --- | --- |
| A, B, D-pad up, left stick up | jump (swipe up) |
| D-pad down, left stick down | slide (swipe down) |
| D-pad left/right, left stick left/right, L / R | turn, change lane, steer the balloon (swipe left/right) |
| X, Y | power-up (double tap) |
| ZL / ZR | tilt left / right (coins at the side of the path, the balloon) |
| + / − | pause and resume |

In the menus (and the pause menu, the results), a pointer:

| Switch | Menus |
| --- | --- |
| Either stick, D-pad | move the pointer |
| A | touch the screen under the pointer (hold it to drag a list) |
| B, + / − | back |

The touch screen works as on a phone (handheld). In `config.ini`,
`buttons_make_swipes = false` leaves touch only in runs and
`tilt_with_zl_zr = false` turns the tilt off.

## The picture

The game was made for a phone held upright: by default it is drawn 9:16,
centred with black bars. `aspect` in `config.ini` also has `3:4` (a bigger
picture) and `16:9` (the whole screen; some menus then show panels that
should stay off-screen).

## Video rewards

The continue after a fall can be offered for a video. The button is there
and the continue is given at once, with no video (there are no ads in the
port). `ad_rewards = false` in `config.ini` takes the button away.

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
