<p align="center">
  <img src="docs/images/banner.png" width="640" alt="Jet Set Radio Future Unleashed">
</p>

# JSRF Unleashed NX: Jet Set Radio Future for Nintendo Switch

**This is the Nintendo Switch port of JSRF Unleashed, created by JuMatt. The original project lives at https://github.com/JuMatt/JetSetRadioFuture-Unleashed. This repository is the Switch port of it, and everything here builds on his work.**

This page describes the current main branch, after the v0.5.7 release.

JSRF Unleashed NX runs the JSRF Unleashed recomp as a homebrew `.nro` on a
modded Nintendo Switch running Atmosphère, launched through title takeover.
It boots and plays on real hardware. It needs the files from your own copy of
the game, the standalone US disc: no game data is included in this repository
or in the release downloads.

**It boots and plays.** Logos, title, saving and loading, character
select and gameplay all work on real hardware. At stock clocks
(CPU 1020 / GPU 384 / memory 1331 MHz), the heaviest route we
measure, the 99th Street tower patrol, ran at 36 to 38 steps a
second in our last full measurement (v0.5.5 base), and lighter
areas hold the game's 60 frames a second cap. A step is one
guest simulation step, so steps a second is the frame rate on
the patrol.
It has not been played from start to finish, so later areas should
be expected to have bugs. The port's status and open issues are kept in the
[Switch port notes](docs/switch-port.md), and how it is
tested in the [testing notes](docs/switch-testing-notes.md).
Switch bugs are best reported as an issue in this repository, with
the run's `Logs/last-run.log` attached (the log is off by default:
set `log=1` in `options.txt` and play up to the problem again).

Like the upstream project, this is an unofficial fan project: it is
not affiliated with or endorsed by SEGA or Smilebit, *Jet Set Radio
Future* is © SEGA, and the licences in this repository cover the code
only. No game data is included or distributed; see
[Legal notice](#legal-notice).

Full credits are in the [Credits](#credits) section below.

## Screenshots

The in-game menu on the Switch build, opened with Minus:

![The Info page of the in-game menu, showing the build version](docs/images/menu-file.jpg)

![The Display page of the in-game menu](docs/images/menu-display.jpg)

![The Music page of the in-game menu](docs/images/menu-music.jpg)

![The Developer page of the in-game menu](docs/images/menu-developer.jpg)

![Shibuya Terminal with the frame rate counter on](docs/images/gameplay-fps.jpg)

## Nintendo Switch port

The easy path is the release: download it, copy it to the SD card, add the
files from your own copy of the game, and launch. The Switch port can be had
two ways, a prebuilt download or a build from source; both need the files
from your own copy of the game.

- **Prebuilt:** download the Switch zip from this repository's
  [latest release](https://github.com/Eladerino/JetSetRadioFuture-Unleashed-NX/releases/latest)
  (the file is named `jsrf-unleashed-<version>-switch.zip`) and
  extract it at the root of the SD card. It puts
  `jsrf-unleashed.nro`, `options.txt`, a `READ-ME-FIRST.txt`,
  `LICENSE`, `NOTICE`, the `LICENSES/` folder and an empty
  `game/` folder in
  `sdmc:/switch/jsrf-unleashed/`. Then put your game files in that
  `game/` folder: either the extracted files (`default.xbe` and
  `Media/`) or a single `.iso` of the US disc, which the first launch
  unpacks into the folder (leave a few GB free on the card for the
  unpack, and expect that first launch to take a few minutes while
  it works through the disc; later launches start straight away). The `.nro` is the engine and the
  recompiled code only; every texture, model, song and video comes
  from your copy. Saves live in the `save/` folder beside the .nro; copy
  that folder to back them up.
- **Updating:** replace the `jsrf-unleashed.nro` file with the new
  one. Nothing else needs to change unless the release notes say
  so; your `options.txt`, settings and saves are kept as they are.
- **Or build it yourself, from your own disc.** The recompiler turns
  the `default.xbe` on your disc into C on your machine, and that code,
  the game files and the built `.nro` stay there. None of them are in
  this repository and none should be added to it.
- **Launch it through title takeover** (hold R while starting any
  installed game, then pick it in the homebrew menu). Applet mode,
  through the Album, does not give homebrew the memory or the system
  calls the guest memory is built on, and the game says so on screen and
  exits.
- **[`tools/switch/build.sh`](tools/switch/build.sh)** does the whole
  build from a clone of this repository, on Linux or WSL2: installs
  devkitPro if it is missing,
  recompiles from a disc image or an extracted folder, checks the
  result is the standalone US build (9315 of 9324 functions), builds
  the engine and lays out a folder to copy to
  `sdmc:/switch/jsrf-unleashed/`. To reproduce the shipped generated
  code exactly, run the standard regen chain (passes 1 to 3 in
  [`tools/regen/README.md`](tools/regen/README.md)) over
  `port/recomp/gen` after the recompile step; `SKIP_RECOMP=1`
  then reuses the generated code for engine-only rebuilds.
- **Settings live in two files** beside the `.nro`. The in-game
  menu's choices are kept in the `settings` file and survive
  restarts. `options.txt` holds the boot-time settings as plain
  text, and ships in the release at the defaults below. Copying a
  new `.nro` over the old one keeps both files; one caution:
  extracting the whole release zip over an existing install
  replaces `options.txt` with the fresh release defaults, so
  upgrade by copying the `.nro` only, or keep your `options.txt`
  aside first. It
  covers the picture (the widescreen setting: on by default, the
  4:3 image stretched to fill the screen, title and menus included;
  off, the picture stays 4:3 with bars down the sides; `wide_true=1`
  turns on the experimental True Widescreen), internal
  resolution (1x to 4x), anisotropic filtering,
  the frame rate cap, the post-processing defaults, the shader cache, the run log (off by default;
  `log=1` writes one), and `fast_gpu`, the asynchronous
  GPU path, which is on by default on Switch; `fast_gpu=0` falls back
  to the serial path.
- **An in-game menu:** hold Minus (or tap it, or press L+R and Minus
  together) to open the tabbed overlay, with the selected option's help
  text beside it. It has seven pages: Display, Graphics, Controller,
  Cheats, Music, Developer and Info. Choices are kept in the settings
  file beside the .nro (some rows also write `options.txt`) and survive
  restarts unless marked session-only. Display carries just the frame
  settings (render scale, the frame rate cap, the counters). Graphics
  carries the picture (the widescreen setting, an experimental True
  Widescreen that shows more of the city instead of stretching,
  anisotropic filtering, and Smooth Cut-out Edges, off by default,
  which removes the dark outline leaves and fences get above 1x),
  a post-processing section (a CRT filter,
  a vignette, anti-aliasing and sharpening, all off by default) and
  a HUD section: Show Area Names, a short banner naming each area as
  you start skating in it (on by default; off is the game as it
  shipped), and HUD Style, Classic (the game's own, the default) or an
  experimental Remade style that redraws the health bar, spray cans
  and speed meter sharp at any resolution and at the screen's edges.
  Controller carries the right-stick camera (the camera eases back
  when released by default, and does not hold its view unless you
  turn that on), a Rumble switch (on by default, as on the Xbox) and
  Quick Start, off by default, which lets Start or A hurry the graffiti
  warning before the title (from the next start). Music plays a
  track, selects one of the game's whole DJ mixes for the next stream
  open, or plays your own tracks: `.ADX` files dropped in the
  `custom_tracks` folder beside the .nro are checked when the menu
  opens. Music also assigns a soundtrack per free-skate area (the
  game's track sets, a DJ mix, or a custom file), with a NOW PLAYING
  banner naming what just started. Its 14 map destinations follow
  JuMatt's upstream 0.6.6 selector data. Cheats separates session-only
  effects from map jumps that may affect save flow. Info lists the
  build and the credits, and carries Reset All Settings, which puts
  every setting on every page back to the values a fresh install
  starts with (your save is not touched).
- **Performance and overclocking:** the recommended settings are the
  shipped defaults (render scale 1x, post-processing off, anisotropic
  filtering 4x, the 60 fps cap, every diagnostic and the run log off).
  The post-processing settings are a matter of taste; render scale
  above 1x is the setting that costs.
  The patrol figures above are at stock clocks (CPU 1020 MHz,
  GPU 384 MHz handheld and 768 MHz docked, memory 1331 MHz
  handheld and 1600 MHz docked). **Overclocking is optional and at your
  own risk:** it makes the console run hotter, drains the battery
  faster, can cause crashes and may shorten the hardware's life, and
  launch-model consoles have the least headroom. The clocks used
  here were set with
  [HorizonOC](https://github.com/Horizon-OC/Horizon-OC/releases);
  the standard tool is
  [sys-clk](https://github.com/retronx-team/sys-clk), whose own
  limits are lower than that. The port runs at stock
  clocks too, just slower.
- **With `log=1`, each run writes `Logs/last-run.log`** in the
  port's folder (the previous run is kept as `previous-run.log`). After a run,
  [`tools/switch/prof.sh`](tools/switch/prof.sh) on the build machine
  turns the log's profile into a per-function breakdown, resolved
  against the `.elf` of the build that produced it.
- **[`tools/switch-spike`](tools/switch-spike/README.md)** is a small
  test program, no game files involved, that runs the Switch
  guest-memory layer
  ([`src/platform/switch_mem.c`](src/platform/switch_mem.c)) at full
  scale on the console. `tools/switch-spike/host/run.sh` runs the same
  checks on Linux against a stand-in for the Switch system calls.

The Switch-specific code is `port/switch/` (the libnx glue: launch
check, SD card layout, options, logging, crash report) and
`src/platform/switch_mem.c`, plus `__SWITCH__` branches in the shared
code. Where the Switch build differs from the desktop defaults, the
difference is a runtime option with the desktop behaviour one setting
away.

## Upstream project

The folded sections below are the upstream project's own documentation
(JSRF Unleashed by JuMatt), kept on this page for reference. The Switch port
itself is covered above. Upstream's downloads are the Mac, Windows, Linux,
Android and iOS builds; the Switch build is this fork's, in the section above.

<details>
<summary>Upstream project: about</summary>

## About

**Jet Set Radio Future, running natively on Nintendo Switch, Mac, Windows, Linux, Android, iPhone and iPad.** Not an emulator — the
game's own code, statically recompiled into C and built as a native
application.

> **This project is about one game.** It is not an Xbox emulator and it will
> not run other Xbox titles. Everything here — the graphics translation, the
> audio path, the file layout, the per-function fixes — is aimed at getting
> *Jet Set Radio Future* right. If you want to run Xbox games in general, you
> want [xemu](https://xemu.app); if you want to port a different Xbox title,
> you want the [toolkit this is built on](docs/xboxrecomp-toolkit.md).

**You need your own copy of the game.** The download is the engine only — no
game files, no textures, no music, no video. It plays the files from a disc
you own.

</details>

<details>
<summary>Upstream project: downloading and installing</summary>

## Download

| Platform | Download |
|---|---|
| macOS 12 or later, Apple Silicon (M1 or later) | [JSRF-Unleashed-macOS-arm64.zip](https://github.com/JuMatt/JetSetRadioFuture-Unleashed/releases/latest/download/JSRF-Unleashed-macOS-arm64.zip) |
| Linux, x86_64 (glibc 2.34 or later: Ubuntu 22.04, Debian 12, Fedora 36 and newer) | [JSRF-Unleashed-linux-x86_64.tar.gz](https://github.com/JuMatt/JetSetRadioFuture-Unleashed/releases/latest/download/JSRF-Unleashed-linux-x86_64.tar.gz) — less tested than the Mac build |
| iPhone and iPad, iOS 15 or later (iPhone XS or newer recommended) | [JSRF-Unleashed-iOS.ipa](https://github.com/JuMatt/JetSetRadioFuture-Unleashed/releases/latest/download/JSRF-Unleashed-iOS.ipa) — less tested on iPads |
| Windows 10 or 11, 64-bit | [JSRF-Unleashed-windows-x86_64.zip](https://github.com/JuMatt/JetSetRadioFuture-Unleashed/releases/latest/download/JSRF-Unleashed-windows-x86_64.zip) — tested under Wine |
| Android 10 or later, 64-bit, Snapdragon 8 Gen 1 or newer | [JSRF-Unleashed-android-arm64.apk](https://github.com/JuMatt/JetSetRadioFuture-Unleashed/releases/latest/download/JSRF-Unleashed-android-arm64.apk) — tested in the Android emulator |
| Nintendo Switch, Atmosphère (this fork) | [Latest Switch release](https://github.com/Eladerino/JetSetRadioFuture-Unleashed-NX/releases/latest) — download the `jsrf-unleashed-<version>-switch.zip` file on that page: the `.nro`, the settings file and an empty `game/` folder; see [Nintendo Switch (this fork)](#nintendo-switch-port) above |

Every version is on the [Releases](https://github.com/JuMatt/JetSetRadioFuture-Unleashed/releases) page; what changed is in the [changelog](CHANGELOG.md).

### Installing on macOS

1. Unzip, and move **JSRF Unleashed** to Applications (or wherever you like).
2. Open it. The app is not notarised by Apple — that needs a paid developer
   account — so the first time, macOS says it cannot check it. Click
   **Done**, open **System Settings › Privacy & Security**, find
   *"JSRF Unleashed" was blocked* and click **Open Anyway**. (On macOS 13 or
   earlier, right-click the app and choose **Open** instead.) This is needed
   once.
3. It asks where your game is: pick the folder that contains `default.xbe`,
   or a disc image (`.iso`), which it unpacks once by itself — nothing else to
   install. You can also drop either onto the app. It remembers the choice,
   and if the files are not the right ones (another build of the game,
   another game's disc, a zip), it says what they are.

Saves are kept in the game folder, in `UDATA` (where an Xbox keeps them), so
copy that folder to back them up, and keep it if you replace the game files.
Each run writes `last-run.log` into the game folder (with a few older ones in
`logs/`) — attach it when you report a bug.

### Installing on Windows

1. Unzip the archive anywhere, and keep the `engine` folder beside
   **JSRF Unleashed.exe**.
2. Run **JSRF Unleashed.exe**. It is not signed (that costs money every
   year), so the first time Windows may say it protected your PC: click
   **More info**, then **Run anyway**.
3. The first time, it asks where to keep its settings, cache, logs and
   unpacked disc images: in its own folder (**portable** — the whole folder can
   then move, to another computer or onto a USB drive or SSD) or in
   `%LOCALAPPDATA%\JSRF Unleashed`. Then where your game is: pick the folder
   that contains `default.xbe`, or the folder with your disc image (`.iso`) in
   it, which it offers to unpack once. It remembers the choice.

It needs graphics drivers with OpenGL 3.3, which any GPU from the last ten
years has; on a laptop with two GPUs it asks for the dedicated one (NVIDIA or
AMD). The **Video** menu at the top of the window sets the resolution, from
1× to 6× the Xbox's 640×480 (2× by default; 6×, 3840×2880, is for a 4K
screen; the game restarts to apply it), the anti-aliasing (SMAA, MSAA 2× to
8×, or both), the picture (4:3, 16:9, or 21:9 for an ultrawide screen) and
full screen, all of them remembered: the game starts the way it was left, in
full screen or in a window (`--fullscreen` and `--windowed` choose for one
start). The same are on
**F9**, **F8**, **F10** and **F11** (or Alt+Enter), which also work in full
screen, where the menu is hidden. **Controls › Camera on the Right Stick**,
or **F7**, turns the right-stick camera (below) off and on.
Controllers work through SDL: Xbox, PlayStation, Switch Pro and many more.
Saves are kept in the game folder, in `UDATA`, as on the Mac. The
`README.txt` inside lists the options and where the settings and logs
(`last-run.log`) are kept. A portable install is a file named `portable.txt`
beside **JSRF Unleashed.exe**: `--portable` makes it later (settings come
along), and deleting it goes back. The Linux build has the same switch.

On a Mac, the Windows build also runs in [CrossOver](https://www.codeweavers.com/crossover)
(a Windows 10 64-bit bottle, then **Run Command…** on JSRF Unleashed.exe),
but the Mac build is the better choice there.

### Installing on iPhone or iPad

The app is not on the App Store, so it is installed with **AltStore**, which
signs it with your own Apple ID. The steps below use a Mac (AltServer also
runs on Windows: see [altstore.io](https://altstore.io)).
[SideStore](https://sidestore.io) and [Sideloadly](https://sideloadly.io) work
too, with the same source or the `.ipa` from the release.

**1. Install AltStore** (once)

1. Download [AltServer for macOS](https://cdn.altstore.io/file/altstore/altserver.zip),
   unzip it, move **AltServer** to Applications and open it. It lives in the
   menu bar.
2. Plug the iPhone into the Mac, unlock it, and tap **Trust** if it asks.
3. In Finder, select the iPhone and tick **Show this iPhone when on Wi-Fi**,
   so AltStore can refresh apps later without the cable.
4. Click the AltServer icon in the menu bar › **Install AltStore** › your
   iPhone, and sign in with your Apple ID. If it asks to install a Mail
   plug-in, follow its instructions.
5. On the iPhone: **Settings › General › VPN & Device Management** › your
   Apple ID › **Trust**.
6. **Settings › Privacy & Security › Developer Mode** (iOS 16 or later): turn
   it on and let the phone restart.

**2. Install JSRF Unleashed**

7. Open AltStore › **Sources** › **+**, and paste:

   ```
   https://raw.githubusercontent.com/JuMatt/JetSetRadioFuture-Unleashed/main/altstore/source.json
   ```

8. **Browse** › **JSRF Unleashed** › **FREE**. New versions show up there as
   updates.

**3. Add your game**

9. Open JSRF Unleashed once. It creates its folder and shows where the game
   goes.
10. Copy the game into **On My iPhone › JSRF Unleashed**: this folder, and
    nowhere else. Copy either the disc image (`.iso`) or the extracted game
    folder (the one with `default.xbe` in it; see [Your game files](#your-game-files)):
    - from the Mac: Finder › your iPhone › **Files** tab, and drag it onto
      **JSRF Unleashed**;
    - on the iPhone: in the **Files** app, from iCloud Drive, Google Drive or
      wherever it is.
11. Back in the app: for an `.iso`, tap **Unpack** (once, a minute or two; it
    then offers to delete the image). Then the game starts.

> **Updates:** when a new version is out, AltStore shows it in **My Apps**:
> tap **Update** (with AltServer reachable, as for a refresh). It installs
> over the app and keeps the game and your saves; deleting the app first
> deletes them.
>
> **Free Apple ID:** the app stops opening after **7 days**. Refresh it in
> AltStore › **My Apps** › **Refresh All**, with the Mac on the same Wi-Fi and
> AltServer running. A free Apple ID also allows only 3 sideloaded apps at a
> time, AltStore included.
>
> **In the EU**, use this AltStore (AltStore Classic), not AltStore PAL: PAL
> only installs apps notarised by Apple.

A controller is the way to play (any one iOS supports: Xbox, PlayStation,
MFi, Backbone and the like). Without one, the app shows on-screen controls,
with Start and Back at the top. The ⚙ button has the picture (**16:9**, the
default; **Fill the screen**, the game widened to the whole of an iPhone's
screen; or the console's **4:3**), the on-screen controls, the resolution
and the anti-aliasing (SMAA, MSAA, or both).
Saves are kept inside the game's folder (in
`UDATA`), so deleting or replacing that folder deletes them too; each run's log
is in `Logs`.

The game's memory map needs 4 GB of address space, which recent iPhones give
an app. If an older device does not, the app says so when it starts.

### Installing on Android

1. Download **JSRF-Unleashed-android-arm64.apk** on the phone and open it.
   It is not on Google Play, so Android asks you to allow installing apps
   from your browser (or file manager): allow it, then **Install**.
2. Open **JSRF Unleashed**. It shows where the game goes, and two ways to put
   it there (see [Your game files](#your-game-files)):
   - **Choose the disc image (.iso)**: pick your image, wherever it is; the
     app unpacks it once into its own folder (about 3 GB of free space);
   - or copy the extracted game folder (the one with `default.xbe` and `Media`
     in it) from a computer over USB, named `game`, into
     `Android/data/com.jumatt.jsrfunleashed/files/`, then tap
     **I copied the folder: start**.
3. The game starts, and from then on it starts straight away.

A controller is the way to play: Xbox, PlayStation, Switch Pro and others,
over Bluetooth or USB. Without one, the app shows on-screen controls, as on
iPhone, with Start and Back at the top; Android's Back is the Xbox Back
button. The ⚙ button has widescreen, the on-screen controls and the
resolution (used from the next start). Saves are kept in the game folder (in
`UDATA`), so **uninstalling the app deletes them** with the game: copy `UDATA`
somewhere first. Each run's log is
`Android/data/com.jumatt.jsrfunleashed/files/Logs/last-run.log`.

It needs Android 10 or later on a 64-bit phone or tablet with a Snapdragon 8
Gen 1 or newer: the game runs on the phone's processor, so a slower one lags
whatever the resolution. So far it has been run in the Android
emulator only — unpacking a disc image, boot, title, attract demo, the
on-screen controls — not on a phone yet: reports are welcome.

### Installing on Linux

Extract the archive anywhere and run `./jsrf-unleashed`. The first time, it
asks for the folder that contains `default.xbe`, or the one your disc image
(`.iso`) is in (with a folder picker if `zenity` or `kdialog` is installed,
otherwise in the terminal), and remembers it; an image is unpacked once, by
the game itself. `./jsrf-unleashed /path/to/game.iso` works too. `./jsrf-unleashed --install` adds it to your applications menu. It needs
OpenGL 3.3 drivers and an X11 or Wayland desktop; SDL2 is bundled. The
`README.txt` inside lists the options (`--scale`, `--fullscreen`, `--choose`)
and where settings, saves and logs are kept.

On Linux the keyboard layout is the same as below; **F11** (or Alt+Return)
toggles full screen, **F10** the picture (4:3, 16:9, 21:9), **F9** sets the resolution (1× to
6×; the game restarts to apply it), **F8** the anti-aliasing (SMAA, MSAA,
or both) and **F7** turns the right-stick camera (below) off and on.

### Your game files

You need the **standalone USA (NTSC-U) disc** of *Jet Set Radio Future* — the
game code inside the app is translated from that disc's executable, address
for address, so other builds of the game will not work: the European and
Japanese releases, and the **Sega GT 2002 + JSRF combo disc** (the one that
came with the Xbox), whose JSRF is a different, later build. Every app checks
the files before starting and says what they are if they are not the right
ones. Make an image of your own disc (`.iso`), or extract it: you want the
folder with `default.xbe`, `Media/` and the rest.

</details>

<details>
<summary>Upstream project: playing</summary>

## Playing

**Controller:** any pad macOS recognises — Xbox, DualSense, DualShock 4 and
others, over Bluetooth or USB. On Windows, Linux and Android, any pad SDL
knows.

**Keyboard.** Keys go by position, so `W A S D` on a QWERTY keyboard is
`Z Q S D` on an AZERTY one:

| Key | Does | Key | Does |
|---|---|---|---|
| W A S D | move (left stick), menus | Arrow keys | camera (right stick) |
| Space or J | A — jump | K | B |
| H | X | L | Y |
| E | R trigger — talk, spray | Q | L trigger |
| R | Black | F | White |
| Return | Start | Esc | Back |
| C / V | left / right stick click | | |

**Controls › Keyboard…** in the menu bar shows the same list.

**The camera on the right stick** (on by default, on every platform): the
right stick — or the arrow keys — turns the camera around the skater and
tilts it, and it eases back behind them when you let go; the L trigger still
puts it straight behind at once, as in the original game. Turn it off for the
original camera: **Controls › Camera on the Right Stick** on the Mac, **F7**
(or the Controls menu) on Windows, **F7** on Linux, and the settings on the
iPhone and on Android.

**Video menu:**
- **Resolution** — the internal resolution, 1× to 6× (2× by default; 6×,
  3840×2880, is for a 4K screen). The game restarts to apply it.
- **Anti-aliasing** — smooths the jagged edges, two ways that can be used
  together. **SMAA** is a quick pass over each finished frame, on or off at
  once. **MSAA** 2×, 4× or 8× draws every edge with that many samples a
  pixel: cleaner, and more work for the GPU; on Metal the game restarts to
  apply it. Both are off by default.
- **Renderer** — Metal (the default) or OpenGL. The game restarts to apply it.
- **Full Screen** — Ctrl ⌘ F.
- **4:3**, **Widescreen (16:9)** — ⇧ ⌘ W, **Ultrawide (21:9)** — ⇧ ⌘ U. The
  game is shown at that shape with a wider field of view, not stretched. On
  an ultrawide screen 21:9 is the screen's own shape (2560×1080, 3440×1440,
  up to 2.4:1), so the picture fills it; on any other screen it shows between
  bars. The HUD keeps its shape and sits at the screen's edges; menus and
  dialogue stay in the middle. The title screen stays 4:3.

</details>

<details>
<summary>Upstream project: status</summary>

## Status

Playable, early, and not yet played from start to finish.

| | |
|---|---|
| Title, menus, new game, saving and loading | works |
| New Game through the tutorial, the DJ K scene and Dogenzaka Hill | works — the part played and tested most |
| Skating, grinding, tricks, graffiti, the pause map | works |
| Music, sound effects, voices | works |
| Widescreen 16:9 and 21:9 (and the whole screen, on iPhone) | works in game; the title screen stays 4:3 |
| Linux build | boots, menus, starting a new game; far less played than the Mac build |
| Windows build | tested under Wine |
| iPhone / iPad build | plays on iPhone; less tested on iPads |
| Android build | boots to the title and the attract demo in the Android emulator; not yet tried on a phone |
| Later areas | little tested — expect bugs |
| Known issues | an occasional "disc error" screen during a load |

Found a bug? [Open an issue](https://github.com/JuMatt/JetSetRadioFuture-Unleashed/issues)
with your `last-run.log` and what you were doing.

</details>

<details>
<summary>Upstream project: why static recompilation</summary>

## Why static recompilation

The game's x86 machine code is translated, function by function, into C, which
is then compiled for whatever CPU you are on. There is no interpreter and no
JIT at runtime. Two things follow from that:

- **It is fast.** The game's logic runs as native code, at native speed.
- **It can ship where JITs cannot.** iOS forbids runtime code generation, which
  is why there is no real Xbox emulator on an iPhone. A statically recompiled
  binary has nothing to generate — which is why there can be an iPhone build
  at all.

What still has to be emulated is the *hardware*: the NV2A graphics processor,
the MCPX audio processor, and the Xbox kernel the game calls into. Those parts
come from the toolkit and from [xemu](https://xemu.app), whose NV2A and APU
work this stands on.

</details>

<details>
<summary>Upstream project: building from source</summary>

## Building from source

The generated code — over a million lines of C translated from the game's
executable — is not in this repository and will not be: it is derived from
SEGA's binary. You make it on your own machine, from your own `default.xbe`
(the standalone USA disc's, as for the downloads), with the tools in
[`tools/`](tools), then build the engine around it. The tools run wherever
Python does, and every platform builds from the same generated code.

1. **Get the source and Python.** You need git, CMake, a C compiler and
   Python 3.10 or later, with one Python package,
   [capstone](https://www.capstone-engine.org):

   ```sh
   git clone https://github.com/JuMatt/JetSetRadioFuture-Unleashed.git
   cd JetSetRadioFuture-Unleashed
   python3 -m venv .venv
   . .venv/bin/activate
   pip install capstone
   ```

   On Linux, `bash tools/linux/install_deps.sh` installs the rest (Debian,
   Ubuntu, Arch, Fedora; it asks for your password, because it installs
   packages with `sudo`). On a Mac, Xcode's command-line tools
   (`xcode-select --install`) and CMake are all it takes. If you open a new
   terminal later, run `. .venv/bin/activate` again first.

2. **Add your game's executable.** Copy `default.xbe` into a folder called
   `game_files`, or take it straight from a disc image:

   ```sh
   mkdir -p game_files
   python3 -m tools.xiso get /path/to/game.iso default.xbe -o game_files/
   ```

3. **Translate it to C.** A few minutes; the result goes in `port/recomp/gen`,
   which git ignores (it is made from the game, so it stays on your machine):

   ```sh
   python3 -m tools.xbe_parser game_files/default.xbe --json game_files/default_analysis.json
   python3 -m tools.disasm game_files/default.xbe
   python3 -m tools.func_id game_files/default.xbe
   python3 -m tools.abi_analysis game_files/default.xbe
   python3 -m tools.recomp game_files/default.xbe --all --split 1000 --back-edge-yield \
       --exclude-manual port/recomp_manual.c --gen-dir port/recomp/gen
   ```

   The last command should report `9333/9342 functions (0 failed)`: the other
   nine are written by hand, in [`port/recomp_manual.c`](port/recomp_manual.c).

4. **Build the engine and package it.** On Linux:

   ```sh
   cmake -S port -B build -DCMAKE_BUILD_TYPE=Release -DNV2A_GL_CONTEXT=sdl
   cmake --build build -j"$(nproc)"
   launcher/linux/package.sh build/jsrf_recomp "$(pkg-config --variable=libdir sdl2)/libSDL2-2.0.so.0"
   ```

   That makes `JSRF-Unleashed-linux-x86_64.tar.gz`, which works like the
   download (see [Installing on Linux](#installing-on-linux)). It uses your
   system's SDL2, so it is for the machine that built it; the release recipe
   at the top of [`launcher/linux/package.sh`](launcher/linux/package.sh) makes
   one that runs elsewhere too. On a Mac:

   ```sh
   cmake -S port -B build -DCMAKE_BUILD_TYPE=Release
   cmake --build build -j"$(sysctl -n hw.ncpu)"
   launcher/package_mac.sh build/jsrf_recomp
   ```

   which makes the app, zipped.

The other platforms take the same `port/recomp/gen`. For Android, see
[launcher/android/README.md](launcher/android/README.md): the NDK, SDL 2.32's
source and [`launcher/android/build_apk.sh`](launcher/android/build_apk.sh)
make the `.apk`, with no Gradle. For iPhone and iPad, see
[docs/ios.md](docs/ios.md) (Xcode's iOS SDK, the same CMake project,
[`launcher/ios/package_ios.sh`](launcher/ios/package_ios.sh) for the `.ipa`).
The Windows build is cross-compiled on Linux with
[llvm-mingw](https://github.com/mstorsjo/llvm-mingw) and the toolchain file
[`launcher/windows/llvm-mingw.cmake`](launcher/windows/llvm-mingw.cmake);
[`launcher/windows/package.sh`](launcher/windows/package.sh) packages it and
records the rest (SDL2, libepoxy). How the Mac and iPhone renderer works is in
[docs/metal-backend.md](docs/metal-backend.md), and the toolkit itself in the
[getting-started guide](docs/GETTING_STARTED.md). The version comes from the
git tag the tree is at.

The downloads are still built from code that an earlier version of these
tools generated, until code generated as above has been played through, with
two tables of functions its discovery pass had missed (`recomp_seeded.c` and
`recomp_holes.c`, see `port/recomp_manual.c`). Today's tools find those
functions themselves, and a build whose generated code has neither file gets
empty tables in their place.

</details>

## Credits

- **Original project:** JuMatt, creator of JSRF Unleashed, the project this
  repository ports to the Switch. The original project lives at
  [JuMatt/JetSetRadioFuture-Unleashed](https://github.com/JuMatt/JetSetRadioFuture-Unleashed);
  this repository is the Switch port of it.
- **Switch port (JSRF Unleashed NX):** Eladerino
- **Brazilian Portuguese translation:** Hise
- [xboxrecomp](https://github.com/sp00nznet/xboxrecomp) — the static
  recompilation toolkit this is a port on top of. Its documentation is kept at
  [docs/xboxrecomp-toolkit.md](docs/xboxrecomp-toolkit.md).
- [xemu](https://xemu.app) — the NV2A and MCPX APU hardware models, without
  which none of the graphics or audio would exist.
- Dear ImGui — the library the in-game menu is drawn with.
- [JSRF-PC](https://github.com/spriteice/JSRF-PC) — the fork the
  in-game menu's design and code were adapted from.
- [JuMatt/JetSetRadioFuture-Unleashed](https://github.com/JuMatt/JetSetRadioFuture-Unleashed/commit/df1af3d0c01fd93800876183f73976ad4aa92e29) — the free-skate
  map names and mission IDs follow its 0.6.6 selector.
- [jsrf-nx](https://github.com/skeammer/jsrf-nx) — skeammer's Switch
  port of the same project: the stretch view's approach came from
  it, and its findings log has been a second set of measurements
  to check against.
- devkitPro and libnx — the homebrew toolchain and library the
  Switch build is made with.
- The title lettering in the banner is set in
  [Nise JSRF](https://www.dafont.com/nisejsrf.font), a free font by Yoyo.
- Smilebit and SEGA, who made the game.

## License

MIT for this project's own code; the MCPX audio-processor code extracted from
xemu is LGPL-2.1-or-later. See [LICENSE](LICENSE) and [NOTICE](NOTICE).

## Legal notice

The releases contain the engine: the runtime (the kernel layer and the
graphics and audio hardware models) and the game's own code, machine-translated
to native code. They contain **no game data** — no textures, models, music,
video or text — and do nothing without the files from your own copy of the
game. This repository holds no game code at all; that is generated on your
machine from your own disc. It is the same approach as
[Ship of Harkinian](https://github.com/HarbourMasters/Shipwright) and
[Zelda 64: Recompiled](https://github.com/Zelda64Recomp/Zelda64Recomp).

*Jet Set Radio Future* is © SEGA. This is an unofficial fan project, not
affiliated with or endorsed by SEGA. If you represent a rights holder and have
a concern, please open an issue.

## AI assistance

This project is developed with help from AI coding tools. All code is reviewed and tested by the maintainer before it is committed.
