<p align="center">
  <img src="docs/fast/icon.png" width="128" alt="FAST RMX Recomp icon">
</p>

<h1 align="center">FAST RMX Recomp</h1>

<p align="center">
  <b>FAST RMX (Nintendo Switch, 2017), running as a native Windows program.</b><br>
  A static recompilation, not an emulator. Bring your own copy of the game.
</p>

<p align="center">
  <a href="https://github.com/hcc35980-ai/FASTRMX-Recomp/releases/latest"><b>Download the latest release</b></a>
</p>

<p align="center">
  <a href="https://recomplauncher.com/game/fastrmx-recomp"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>
</p>

![A race in FAST RMX Recomp](docs/fast/images/race.jpg)

> [!IMPORTANT]
> **Unofficial fan project.** Not affiliated with Shin'en Multimedia or Nintendo. **No game files and no game code
> are included**, in this repository or in the downloads. You need your own legally obtained dump of FAST RMX 1.0.0.
> See [NOTICE.md](NOTICE.md).

> [!NOTE]
> **Made almost entirely with AI.** This is a fork of [LAS Recomp](https://github.com/peiikai/LASRecomp) by Peiikai.
> Both the original and this fork were written with Anthropic's Claude (Claude Code), directed and tested by a human.
> Run it at your own discretion.

> [!WARNING]
> **Built and tested on one PC, mainly with AMD hardware.** It hasn't been tested on NVIDIA or Intel graphics cards
> yet, so problems there are likely and I can't reproduce them myself. **NVIDIA testers are very welcome.** If it
> crashes or looks wrong, please [open an issue](https://github.com/hcc35980-ai/FASTRMX-Recomp/issues) and attach
> `log.txt` from the game folder. I'll fix what I can.

## What you get

- The game at your monitor's resolution, up to 4K and beyond, at 60 fps
- Fullscreen or a window of any size, SMAA anti-aliasing, FSR 1 upscaling
- Split screen for 2 to 4 players, each on their own controller
- Xbox, PlayStation and Switch controllers, with rumble, plus keyboard controls you can rebind
- A/B and X/Y swapped to the Xbox-style layout by default (can be turned off)
- One program: a title screen with PLAY, SETTINGS and QUIT that also sets the game up the first time
- An "Unlock everything" button for leagues, cups, tracks and vehicles, and Auto accelerate (Off / Semi / Full),
  both under SETTINGS > GAME
- An in-game menu (F1 or Esc) for settings while you play

## Screenshots

### In the game

| | |
|---|---|
| ![Boosting through the desert city](docs/fast/images/race-desert-1.jpg) | ![Orange phase in the desert city](docs/fast/images/race-desert-2.jpg) |
| ![Overtaking for 6th in the desert city](docs/fast/images/race-desert-3.jpg) | ![A red ship under the gantries](docs/fast/images/race-desert-4.jpg) |
| ![Orange phase past a boost orb](docs/fast/images/race-desert-5.jpg) | ![Boost arrows in the forest](docs/fast/images/race-forest-1.jpg) |
| ![Orange phase through the forest](docs/fast/images/race-forest-2.jpg) | ![Under the bridge in the forest](docs/fast/images/race-forest-3.jpg) |
| ![729 mph in the forest](docs/fast/images/race-forest-4.jpg) | ![Crash in the forest](docs/fast/images/crash-forest.jpg) |
| ![Into the tunnel on the floating islands](docs/fast/images/race-islands-1.jpg) | ![Blue phase speed lines on the floating islands](docs/fast/images/race-islands-2.jpg) |
| ![Orange boost pads on the floating islands](docs/fast/images/race-islands-3.jpg) | ![Sparks flying past the floating islands](docs/fast/images/race-islands-4.jpg) |
| ![Above the clouds on the floating islands](docs/fast/images/race-islands-5.jpg) | ![Orange phase on the floating islands](docs/fast/images/race-islands-6.jpg) |
| ![Split screen](docs/fast/images/splitscreen.jpg) | ![Vehicle select](docs/fast/images/vehicles.jpg) |

### Launcher and settings

| | |
|---|---|
| ![Title screen](docs/fast/images/launcher-play.png) | ![First-time setup: two steps with a progress bar](docs/fast/images/launcher-setup.png) |
| ![Settings: Game (game files, how to play, auto accelerate, unlock everything)](docs/fast/images/launcher-game.png) | ![Settings: Display](docs/fast/images/launcher-display.png) |
| ![Settings: Controls](docs/fast/images/launcher-controls.png) | |

## Quick start

1. **Download** `FASTRMX-v<version>-Windows-x64.zip` from the
   [Releases page](https://github.com/hcc35980-ai/FASTRMX-Recomp/releases/latest) and unpack it anywhere.
   No installer, no administrator rights.
2. **Start `FAST RMX.exe`.** It is the only program: title screen, setup and game.
3. **Step 1 of the setup box: Select game file.** Pick your own `FAST RMX` base game (version 1.0.0) as an
   `.nsp` or `.xci` file. It is unpacked with your console's `prod.keys`. Key files in the usual emulator folders
   are found on their own; otherwise the box asks for the file. **Select folder** takes a folder that already
   holds the extracted game (`exefs` and `romfs`). (`.xci` support is new and less tested than `.nsp`.)
4. **Step 2 runs by itself.** It unpacks the file and rebuilds the game's program for your PC, with a
   progress bar. It takes a few minutes (about 3 minutes on an 8-core CPU), only once. Everything else
   is locked until it is done.
5. **Press PLAY.**

From then on the title screen shows "Game files ready": PLAY starts the game, SETTINGS holds everything else
(display, controls, sound, your game file), and you can come back to it any time before playing.
`"FAST RMX.exe" --direct` skips the title screen and starts the game with your saved settings.

### Updates

When a new release is out, the title screen shows **New version vX.Y.Z is available** and an **UPDATE** entry.
Choose it and the program downloads the release from this GitHub page, checks it, installs it over itself and
starts again. Your game files, saves and settings are not touched. The check is one small request to GitHub when
the title screen opens; turn it off under SETTINGS > GENERAL > Check for updates. (v0.2.0 and older have no
updater: download v0.2.1 or newer by hand once.) Under RecompLauncher the updater is off, because RecompLauncher
installs the releases itself.

Everything the project writes (settings, saves, the shader cache, the unpacked game) stays inside the `FAST RMX`
folder next to the program. Delete the folder and nothing is left behind.

### What you need

| | Minimum |
|---|---|
| OS | Windows 10 or 11, 64-bit |
| CPU | x86-64 with AVX2 and FMA (Intel 4th gen or newer, AMD Ryzen) |
| GPU | Vulkan 1.3 with a current driver |
| RAM | 8 GB |
| Disk | About 3 GB: the release, the unpacked game and the built game code |
| Game | Your own dump of FAST RMX 1.0.0 (title ID `01009510001CA000`), base game |

How to dump your own game and keys from your own console is covered by the Switch homebrew community's guides. This
project cannot help you get the game any other way.

## Controls

| Action | Controller | Keyboard |
|---|---|---|
| Accelerate | A | K |
| Brake | B | J |
| Boost | R | E |
| Steer | Left stick | W A S D |
| Lean left / right | ZL / ZR | 1 / 3 |
| Switch phase | X | L |
| Change view | D-pad up | Up arrow |
| Pause | Plus | Enter |
| In-game menu | Minus + Plus | F1 or Esc |

Every key and button can be changed under SETTINGS > CONTROLS. B on the title screen asks whether to exit.

## What works

| Feature | State |
|---|---|
| Championship, all leagues and cups | Works |
| Split screen, 2 to 4 players | Works (tested with two controllers) |
| Hero Mode | Works (the game unlocks it after a cup win) |
| Options (controls, graphics, volumes) | Works |
| Saves | Work |
| Rumble | Works as ordinary two-motor rumble (no HD rumble detail) |
| **Online play** | **Coming soon.** The menu entry shows a notice |
| **Local wireless play** | **Not supported.** Choosing it freezes the game; restart it |
| Frame generation, FSR 3 / FSR 4 | Not yet |
| Linux, macOS, Steam Deck | Not built or tested for this fork yet |

Only the base game 1.0.0 is supported at the moment. Updates and other versions are refused with a clear message.

## RecompLauncher

The release carries a `recomplauncher.json`, so [RecompLauncher](https://recomplauncher.com/game/fastrmx-recomp) can install the game,
ask for your dump, run the one-time build and show the main settings. Under RecompLauncher all data goes to its
`recompdata` folder. This has been checked against the published guide, but not yet run inside RecompLauncher itself.

> [!NOTE]
> **This is a very early build, only tested on my own PC.** If something doesn't work for you, please
> [report it on GitHub](https://github.com/hcc35980-ai/FASTRMX-Recomp/issues) with `log.txt` from the `recompdata` folder instead of leaving a
> low rating. A report helps far more, because it's how problems on other hardware get found and fixed.

For scripts, the same setup runs without a window:

```
"FAST RMX.exe" --prepare "--game=<your .nsp / .xci or extracted folder>" "--keys=<prod.keys>"
```

It prints `progress <0..1> <text>` lines and exits with 0 when the game is ready.

## Building from source

The build is LAS Recomp's, in an MSYS2 UCRT64 shell on Windows. In short:

1. `powershell -ExecutionPolicy Bypass -File tools\setup_windows.ps1` (MSYS2 with clang, SDL3, FFmpeg, Vulkan, shaderc)
2. `make -j` builds `build/lasrecomp.exe`
3. For a release: `make deps-windows` (LGPL FFmpeg), the code generator helper (PyInstaller with Python 3.12 on
   `tools/lasgen.spec`), `tools/fetch_zig.sh`, hactool 1.4.0 built from source in `build/hactool-src/src`, then
   `tools/release_fast.sh <version>`

`tools/release_fast.sh` checks that the result holds no game code, no GPL codec libraries and no path of the build
machine. More detail is in [docs/BUILD-windows.md](docs/BUILD-windows.md) and in LAS Recomp's README.

## Credits

- **[LAS Recomp](https://github.com/peiikai/LASRecomp) by Peiikai and its contributors.** The recompiler, the
  runtime, the NVN-to-Vulkan renderer, the shader translator, the in-game menu and the game code builder all come
  from it. This project would not exist without it. Its README, with the full list of contributors and libraries, is
  kept at [docs/LAS-RECOMP-README.md](docs/LAS-RECOMP-README.md).
- **[Shin'en Multimedia](https://www.shinen.com)** made FAST RMX. If you enjoy it, buy their games.
- **[hactool](https://github.com/SciresM/hactool) by SciresM** unpacks the `.nsp` with your own keys (ISC).
- **[Zig](https://ziglang.org)** compiles the game code on your PC (MIT; LLVM, Clang and LLD under Apache 2.0 with
  LLVM exceptions).
- **[SDL 3](https://libsdl.org)**, **[FFmpeg](https://ffmpeg.org)** (LGPL build), **[Dear ImGui](https://github.com/ocornut/imgui)**,
  **[Vulkan Memory Allocator](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator)**,
  **[SMAA](https://github.com/iryoku/smaa)**, **[AMD FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR)**,
  **[shaderc](https://github.com/google/shaderc)**, **[Capstone](https://www.capstone-engine.org)**,
  **[Unicorn](https://www.unicorn-engine.org)**, **[PyInstaller](https://pyinstaller.org)**.
- **[ForzaHorizon1-ReImagined](https://github.com/FH1-ReImagined/ForzaHorizon1-ReImagined)** for the shape of this
  repository and its release.
- **[RecompLauncher](https://recomplauncher.com)** for the launcher integration guide.
- The Switch homebrew community's documentation ([Switchbrew](https://switchbrew.org)).

Full licence texts of everything bundled are in `THIRD-PARTY-NOTICES.txt` (in the release: inside the `FAST RMX` folder).

## Legal

FAST RMX Recomp is a fan project. It is not affiliated with, endorsed by or sponsored by Shin'en Multimedia or
Nintendo. *FAST RMX* belongs to Shin'en Multimedia GmbH. No game files, game code, assets or fonts are included. You
must provide your own legally obtained copy of the game. Do not share the game code that is built on your PC.

## License

This project's own code is under the [MIT License](LICENSE), as LAS Recomp's is. Third-party components keep their
own licences: see [NOTICE.md](NOTICE.md) and `THIRD-PARTY-NOTICES.txt`.
