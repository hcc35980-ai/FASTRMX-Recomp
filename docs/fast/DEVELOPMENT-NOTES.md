# FAST RMX: Windows recompilation workspace

Title ID `01009510001ca000`, v0 (base game), NintendoSDK 1.3.1, AArch64.
Engine: Shin'en's in-house **cengine** (`cengine_nx.nss`). Graphics: **NVN**.

## Layout

```
..\extracted\
  nsp\          raw NSP contents (encrypted NCAs, ticket, cert)
  exefs\        compressed NSO modules + main.npdm
  romfs\        819 MB, 3041 game asset files
  control\      control.nacp + icons
  logo\ manual\ meta\
..\tools\hactool\hactool.exe   (SciresM hactool 1.4.0)

recomp\
  extract.ps1        re-runs the whole extraction from the NSP
  pfs0_unpack.py     NSP (PFS0) unpacker used by extract.ps1
  modules.json       segment map, build IDs, and role of every module
  input\nso\*.raw    decompressed NSO images (load these into Ghidra/IDA)
  input\romfs_index\files.tsv   size + path of every RomFS file
  analysis\          put Ghidra projects / exported function lists here
  src\generated\     output of the ARM64 -> C/C++ translator
  src\runtime\       CPU context, memory map, module loader replacement
  src\hle\           host replacements for nn::* SDK services
  src\gfx\           NVN -> D3D12/Vulkan translation layer
```

## What each module is

| Module | Size (.text) | What it is | Plan |
|---|---|---|---|
| `main` | 2.7 MB | Game + cengine. ~5,000 mangled C++ symbol strings | **Recompile** |
| `sdk` | 2.8 MB | nnSdk + libc++ (~13,000 symbols) | **Recompile** (as LAS does); host answers its IPC/SVCs |
| `subsdk2` | | Byte-identical duplicate of `sdk` | Ignore |
| `subsdk3` | 0.7 MB | NVIDIA NVN driver / nvos | Replace with gfx backend |
| `subsdk0` | 172 KB | libcurl | Stub (online only) |
| `subsdk1` | 44 KB | zlib | Host zlib, or lift it |
| `subsdk4` | 60 KB | `nn::vi` display layer | LAS HLE (1 call missing) |
| `rtld` | 12 KB | Dynamic linker | Replace with own loader |

## Asset formats (romfs)

| Ext | Count | Notes |
|---|---|---|
| `.tex` | 1723 | textures (likely Switch block-linear / ASTC; needs deswizzle) |
| `.w3d` / `.w3dr` / `.w3p` | 490 / 33 / 60 | Shin'en model / scene formats |
| `.si` | 238 | unknown |
| `.adpcm` / `.opus` | 228 / 58 | audio (Nintendo DSP-ADPCM, Opus) |
| `.vmc` | 169 | unknown |
| `.shdr` | 21 | **Precompiled NVN (Maxwell) shader binaries.** No GLSL source |
| `.nvibcp` | 12 | HD Rumble vibration patterns |

## Steps

1. **Analysis.** Load `input\nso\main.raw` into Ghidra with the
   [Ghidra-Switch-Loader](https://github.com/Adubbz/Ghidra-Switch-Loader). Load `sdk.raw`
   too so imports resolve. Demangle the symbols, then export the function list
   (address, size, name) to `analysis\functions.csv`.
2. **Import boundary.** List every function `main` imports from `sdk` and `subsdk*`
   (nn::fs, nn::hid, nn::os, nn::audio, nvn*). That list is the HLE surface to
   implement in `src\hle` and `src\gfx`. The game has ~900 distinct `nvn*` call names.
3. **Translation.** Lift `main` `.text` (0x0–0x2ac000) function by function to C,
   in the style of N64Recomp/XenonRecomp. Map `.rodata`, `.data`, and `.bss` into one
   host memory block at the same relative offsets.
4. **Runtime.** Replace `rtld` with a loader in `src\runtime` that applies `main`'s
   relocations and binds imports to the HLE functions.
5. **Graphics.** Translate NVN calls to D3D12 or Vulkan. The `.shdr` files are Maxwell
   binaries, so they must be decompiled to SPIR-V/HLSL (Ryujinx's shader translator
   is the reference) or rewritten by hand. This is the largest single task.
6. **Assets.** Write a `.tex` deswizzler and the `.w3d` loaders only if the game's own
   code doesn't already handle them. Usually the recompiled code reads them directly
   through the HLE `nn::fs` layer pointed at `..\extracted\romfs`.

## Status (2026-12-07)

The port is a fork of LAS Recomp in `..\FASTRecomp` (cloned at `68fae10`). Generator change: `tools/gen.py
--no-game-patches` lifts `main` without LAS's version table, hooks and patches.

```powershell
cd ..\FASTRecomp\tools
.\venv\Scripts\python.exe gen.py sdk  ..\..\extracted\exefs\sdk  0x7004000000 ..\generated\sdk --hle ..\runtime\hle\hle_symbols.txt --simd c
.\venv\Scripts\python.exe gen.py main ..\..\extracted\exefs\main 0x7000000000 ..\generated\main --simd c --no-game-patches
```

| Module | Functions | Jump tables | Untranslated instructions | C output |
|---|---|---|---|---|
| `sdk` | 19,341 | 258 | 0 | 92 files, 54 MB |
| `main` | 12,964 | 152 | 0 | 45 files, 48 MB |

`main` imports 417 symbols ([analysis/main_imports.tsv](analysis/main_imports.tsv): name, module, named in the LAS
runtime). 389 come from `sdk`, which is lifted too. The rest come from the subsdk modules:

- **NVN (`subsdk3`)**: `nvnBootstrapLoader`, `nv::InitializeGraphics`, `nv::SetGraphicsAllocator`, all handled by LAS.
- **`nn::vi` (`subsdk4`)**: 7 handled by LAS; `SetLayerScalingMode` added (`runtime/hle/fast_stubs.c`).
- **zlib (`subsdk1`)**: all 7 bridged to the host's zlib (`runtime/hle/zlib.c`). The game's `z_stream` is the
  AArch64 layout (64-bit `uLong`), so its fields are copied to and from a host stream around each call.
- **libcurl (`subsdk0`)**: 6 stubs that fail with `CURLE_FAILED_INIT` (`runtime/hle/fast_stubs.c`), so online stays off.

### Building

Toolchain: MSYS2 UCRT64 (clang 23.1.6, lld, make, SDL3, FFmpeg, Vulkan, shaderc, zlib) in `C:\msys64`.
Build through the junction `D:\FASTRecomp`: make can't handle the space in `Switch Games`. `PATHMAP=` drops the
debug-path flags, because `cygpath` resolves the junction back to the real path.

```powershell
$env:MSYSTEM='UCRT64'; C:\msys64\usr\bin\bash.exe -lc 'cd /d/FASTRecomp && make -j$(nproc) PATHMAP='
```

Result (2026-12-07): `build\lasrecomp.exe` (the host) and `build\lasgame.dll` (FAST RMX's `main` + `sdk`),
with no errors. Every local change to the fork is in [fastrecomp-changes.patch](fastrecomp-changes.patch)
(apply it in a clean LAS Recomp checkout with `git apply`).

### First boot (2026-12-07)

The game boots to its **title screen** and renders it correctly at 1280×720. It reaches frame 900 at a steady
144 fps on an RX 9070 XT, with no crash:

```powershell
cd D:\FASTRecompuild
.\lasrecomp.exe "D:\Switch Games\FAST-RMX-Switch-NSP-Base-Game\extracted" --play
```

What it took, in the order the boot hit it:

| Blocker | Fix |
|---|---|
| `lasgame.dll` id mismatch | `gen.py` writes the build id in upper case, as the runtime compares it |
| No `nn::init::Start` (SDK 1.3.1: rtld runs startup itself) | `main.c` runs the old startup sequence: libc init, `nnosInitialize`, `nninitStartup`, module constructors, `nnMain` |
| RomFS rejected (no LAS `region_common` file) | `fs.c` accepts the RomFS directory itself |
| LAS-only features read game addresses | a `fast_v0` version entry whose addresses point at a blank page; `game_is_las()` guards the input and warp features |
| `svcBreak` in `RequestUpdateAudioRenderer` | audio renderer writes the render-info block only for REV5+ (the game is REV2) |
| Main thread waits on the controller applet | `nn::hid::ShowControllerSupport` HLE returns success with 1 player |
| Crash decoding music | new `hwopus` service on host libopus (`runtime/services/hwopus.c`) |
| Crash hashing textures | NVN virtual memory pools: `nvnMemoryPoolMapVirtual` and `nvn_pool_addr` resolve texture, buffer and command addresses through the pool's mappings |

### Menus and races (2026-12-07)

Scripted input (`LARECOMP_INPUT`) gets through the main menu, league, cup and ship select into a race
([main-menu.png](main-menu.png), [race-wip.png](race-wip.png)). The race runs and steers, and its HUD, track, sky and
minimap draw. **Lighting is still wrong**: the ship and road are too dark, and the scenery has a coloured haze.

Fixes so far for the 3D scene (all in `runtime/nvn/vulkan`):

| Problem | Fix |
|---|---|
| Lighting read the depth buffer through a second texture object, which had its own empty image | `vk_canon`: textures with the same address, size and format share one image (as Eden/Ryujinx/SMM2 do) |
| Draws skipped while their shader compiled (ship thumbnails missing) | compiles block by default for FAST (`LARECOMP_ASYNC_SHADERS=1` restores background compiles) |
| Exposure went black or white: its mip-chain reduction ran on a rescaled image | mipmapped targets are never rescaled (Ryujinx's rule) |
| A pass could mix scaled and unscaled attachments | one scale per pass (from Savage Wind); never triggered in FAST so far |
| Race was all fog: the deferred lighting samples its G-buffer through rectangle views (texel coordinates), which were sampled as 0..1 | rectangle views (NVN target 7) get `-1/size` in the shader's scale table and `uvs()` multiplies by it (`shader_texture_rect`) |
| The same texture bound to two colour slots | the later slot is left empty |

The race now renders correctly (`race.png`).

Shader preload: FAST's shaders are in its own formats (`.shdr`, models), which the BNSH index cannot read. The
runtime now keeps each shader's code the first time the game uses it (`build/cache/blobs/<hash>.bin`, next to
`cache/shader_seen.txt`) and prebuilds everything seen before at the next start (on by default for FAST;
`LARECOMP_SHADER_PREP=0` turns it off). Measured: 193 variants prepared in 0.33 s, and first-use builds in the
menus-to-race run dropped from 380 to 1. A shader never met before still compiles (blocking) on first use.

Audio: with sound on, a 60 s capture (`LARECOMP_AUDIO_WAV`) is loud and the device consumes it in real time, and music
is confirmed audible in normal play. Not checked: saves, long sessions. Note: the renderer's Link's
Awakening draw hooks (weather, snow, pause fill) are not gated by game and still run for FAST.

Research on other recomps and emulators (what to borrow and why) is summarised in the session notes; the most
useful sources were Savage Wind, xcx-recomp's `docs/maxwell.md`, and Eden's/Ryujinx's texture caches.

## Prior art

Several MIT-licensed Switch recomps already implement steps 3–5 (LAS Recomp, Savage Wind, XCX Recomp,
TotK Recomp). [docs/prior-art.md](docs/prior-art.md) explains how they work, and why forking LAS Recomp is
the recommended base for this port.

## Caveats

- Each of those projects has a per-game generator, not a general tool. Expect to adapt
  their NVN layer and HLE to this game's 2017 SDK (1.3.1).
- Keep this workspace private: it contains the game's copyrighted code and assets.

## Frame rate, music and sharpness (7 Dec 2026)

- **60 fps lock.** FAST leaves its frame rate to the console's display, so on a 144 Hz monitor it ran 2.4x too fast.
  `frame_limit()` in `runtime/nvn/vulkan/device.c` holds each present to 1/60 s (times the game's present interval).
  `LARECOMP_NO_FRAME_LIMIT=1` turns it off. Checked: the race timer advances 6.67 s per 400 frames.
- **Music tempo and dropouts.** The music stream's wave buffers are 960 stereo frames (20 ms) but declare half that
  size. The audio renderer stopped at the declared size, so the music played at double tempo in 10 ms pieces. It now
  plays PCM16 buffers to their end offset for FAST (`runtime/services/audio.c`). A recorded run went from about 1,100
  dropouts to none.
- **Sharpness.** "Match display" never renders below the game's native 1080p for FAST (`runtime/nvn/output_scale.c`);
  a small window shows the 1080p image scaled down.
- Test scripts: `LARECOMP_INPUT` takes the key list itself (`"$(cat file)"`), not a file path. A debug frame only
  covers a whole frame with `LARECOMP_DEBUG_FRAMES=2`.

## Launcher

`runtime/ui/fast_launcher.mm` is FAST's own start screen (shown instead of the LAS one when the game files are FAST
RMX's; `--play` skips it). Pages: Play, Display (with graphics and overlay), Controls, General (with sound, shaders and cache). Screenshots:
`launcher-play.png`, `launcher-controls.png`. Test hook: `LARECOMP_LAUNCHER_SHOT=<frame>:<page 0..3>`.

## Depth read through a second texture object (8 Dec 2026)

FAST creates two NVN texture objects over its main depth buffer and samples the depth through the second one in some
passes. `vk_canon` (runtime/nvn/vulkan/textures.c) maps such twins to one image, but the shader texture lookup
(`texture_info` in `runtime/nvn/vulkan/exec.c`) used the pool entry's texture as it was, so those passes sampled an
empty image and read depth 0 everywhere. `texture_info` now resolves the texture with `vk_canon` first. This fixed:

- the motion blur smearing the whole frame from about 10 MPH (depth 0 made everything count as right at the camera);
  it now streaks only the road near the ship, and the distance stays sharp at 630 MPH;
- the dark, flat track: the sun light, shadows, haze and light shafts are back;
- the start lights and drones at the race start.

`LARECOMP_NO_MOTION_BLUR=1` leaves out the motion blur overlay. Screenshots: `race.png`, `race-start.png`.

## One launcher exe and game selection (8 Dec 2026)

- `FAST RMX.exe` in the game folder is the only thing to start. It is a small stub (`tools/fast_launcher_stub/stub.c`)
  that runs `FAST RMX/lasrecomp.exe`, which sits there with the game code (`lasgame.dll`), the libraries it needs,
  `hactool.exe`, settings, saves and the shader cache. `tools/package_fast.sh "<game folder>"` (MSYS2 UCRT64 shell,
  after `make`) refreshes that folder from a new build. Nothing in it depends on the MSYS2 install or the source tree.
- The start screen's Play page chooses the game (`runtime/ui/fast_game_files.inc`): "Select NSP" unpacks an .nsp with
  the player's own `prod.keys` (looked for in the data folder and the usual emulator key folders, or picked by hand)
  into `FAST RMX/extracted`; "Select folder" takes a folder that already has `exefs` and `romfs`. Either way the main
  program's build ID is checked, and PLAY stays "SELECT GAME" until it reads "Verified - FAST RMX 1.0.0". The choice is
  kept in `fast_game_path.txt`. Test hook: `LARECOMP_FAST_IMPORT=<nsp>` imports, prints the outcome and exits.
- Only FAST RMX 1.0.0 (the base NSP, v0) is accepted: the game code in `lasgame.dll` is recompiled from that exact
  program, and another version needs its own recompile and address table.
- Shaders seen in earlier runs are built before the first frame ("Preload shaders" on the General page, on by default).

## Windowed launcher, exit on B, button swaps (8 Dec 2026)

- **Fullscreen is the game's setting only.** The launcher window is always a window (also when the game returns to
  it); the game goes fullscreen on its first frame (`fast_launcher_run` in `runtime/ui/fast_launcher.mm`).
- **B on the game's title screen asks "Exit game?"** (No / Yes; Yes closes the program). The title screen is known by
  two textures being sampled, the 1700x300 logo and a 1024x241 one that only the title screen has (`g_fast_title_ms`,
  `g_fast_title2_ms` in `runtime/nvn/vulkan/exec.c`; the question is in `runtime/ui/menu.mm`). The logo alone is not
  enough: the loading screens draw it too. Tests: `LARECOMP_TITLE_TRACE=1` logs when the title screen is detected,
  `LARECOMP_TITLE_EXIT=ask|yes` opens the question (and answers Yes) without a controller.
- **Swap A and B, Swap X and Y** on the launcher's Controls page (`face_buttons_by_label`, new
  `face_buttons_swap_xy` in `larecomp.ini`; `label_swap` in `runtime/hle/bindings.c`). Single buttons can still be
  mapped one by one in the key and button map beside them.

## In-game menu in the launcher's look, Zelda entries removed (8 Dec 2026)

- **Look:** for FAST RMX the in-game menu (Esc / Home, the Exit and Quit questions) uses a dark, flat theme with the
  game's pink for the selection, and Bahnschrift in place of Baloo. `plastic_theme()` in `runtime/ui/plastic.mm` has
  the colours; `plastic_add()` there flattens the pieces (small corners, no bevel or gloss). Link's Awakening keeps its
  own look (`game_is_las()`). Pictures: `menu-exit.png`, `menu-bar.png`, `menu-settings.png`.
- **Bar:** Settings, Reset, Quit and the close X only (`bar_has` in `runtime/ui/menu.mm`).
- **Settings:** no Gameplay tab. Left out: aspect ratio, dynamic resolution, ambient occlusion, shadows, frame
  generation, power-up music, reverb, text speed, tilt-shift blur, Hero Mode icon, speedrun timer / LiveSplit,
  D-pad and movement options, controller light, button icons. "Confirm button" is "Swap A and B" here too.

## Launcher at a fixed size, game window size its own setting (8 Dec 2026)

- The launcher window is always 1280x720 and cannot be resized; nothing on its pages changes it.
- **Game window size** (Display page; `game_window_size = WxH` in `larecomp.ini`): 1280x720 up to 5120x2880. It is
  applied when PLAY is pressed (end of `fast_launcher_run`), fitted to the screen if larger; with Remember window size
  the last game window's size is used instead. The launcher's own size is never remembered
  (`g_window_remember_hold` in `runtime/ui/menu.mm`).
- The launcher's dropdown lists show every entry, with padding (they were cut to the window's zero padding).
- Tests: `LARECOMP_LAUNCHER_OPEN=<row label>` opens that row's list for `LARECOMP_LAUNCHER_SHOT`;
  `LARECOMP_LAUNCHER_PLAY=<frame>` presses PLAY.

## Icon and rumble (8 Dec 2026)

- **Icon:** `tools/package_fast.sh` makes it from the dump's own `extracted/control/icon_AmericanEnglish.dat` (corners
  rounded with ffmpeg): `FAST RMX/icon.png` for the window and taskbar, and an .ico inside `FAST RMX.exe`
  (`tools/fast_launcher_stub/mkico.py`, windres). Nothing of the game's is stored in the source tree.
- **Rumble:** works. The game sends vibration through HID 201/206 about 400 times a second (handle 0x3, 160 / 320 Hz
  bands, amplitudes up to 0.75 on bumps); `runtime/hle/input.c` forwards the low / high amplitudes to the pad's two
  motors with `SDL_RumbleGamepad`. The frequencies are not reproduced, so it is ordinary rumble, not HD rumble.
  `LARECOMP_RUMBLE_TRACE=1` logs what the game sends every 2 s.

## Two programs, no console, clean start (8 Dec 2026)

- **`FAST RMX.exe`** starts the game directly with the settings saved on the start screen (`--direct`:
  `fast_direct_root` in `runtime/ui/fast_launcher.mm`; the start screen still comes up while no game files verify).
  **`FAST RMX Launcher.exe`** opens the start screen. Both are `tools/fast_launcher_stub/stub.c` (`-DDIRECT` for the
  first).
- No console window: the stub starts `lasrecomp.exe` with `CREATE_NO_WINDOW`; its output goes to `FAST RMX\log.txt`
  (rewritten at every start).
- One at a time: a named mutex the game inherits; a second start shows "already running". So settings are only
  changed on the start screen while the game is closed.
- PLAY: a dark LOADING picture is drawn, the window takes the game's size or goes fullscreen, LOADING is drawn again,
  then the game boots - the start screen is no longer seen stretched. Started directly, the window is created at the
  game's size (`rt_window_size` in `runtime/ui/menu.mm`).

## Split screen: players 2 to 4 (8 Dec 2026)

- The runtime exposed player 1 only (`GetNpadStyleSet` / `GetNpadState` answered for npad id 0). For FAST RMX ids 1
  to 3 are now the other controllers connected, in the order they were connected (`xpad[]`, `fill_extra`,
  `extra_connected` in `runtime/hle/input.c`). Player 1 keeps the first controller and the keyboard. A controller
  that is another player's no longer becomes player 1's when a button is pressed on it.
- The style-set update events the game binds are signalled again when a controller comes or goes.
- Tested with a scripted player 2 (`LARECOMP_INPUT2`, same syntax as `LARECOMP_INPUT`; it also makes player 2 count
  as connected): Multiplayer > Splitscreen, both join with L+R, the race runs side by side at 60 fps
  (`splitscreen.png`). Not tested: real button presses on the second controller, 3 and 4 players.
- Not done: rumble for players 2 to 4 (`rumble_side` in `runtime/rumble.h` still takes player 1's handles only),
  a second player on the keyboard.
- The profile name the game shows for player 1 is "Player 1" (`runtime/services/acc.c`; it was "Link").

## Menu walk, network menus, unlock everything (8 Dec 2026)

Every entry of the game's main menu was opened with scripted input in a hidden window.

| Menu entry | Result |
|---|---|
| Championship (league, cup, vehicle, race) | works |
| Multiplayer > Splitscreen | works (players 2 to 4) |
| Multiplayer > Online Communication | no crash; stays on "Starting Multiplayer..." and B goes back. No online play. |
| Multiplayer > Local Communication | freezes after "Starting Multiplayer." Not fixed. Do not pick it. |
| Hero Mode | opens; the game itself asks for a won cup first |
| Options > Controls, Graphics, volumes | open and draw correctly |

- `runtime/services/net.c` (new): `nifm:u` and `ldn:u` answered as a console with no network. Before, both menus
  crashed on a null pointer because the services were logging stubs that returned no objects.
- Local Communication was tried two ways (wireless refuses to start; wireless starts and finds nobody). Both end
  with the game's main thread spinning without drawing a frame. Left as is.

**Unlock everything** (launcher > General > Game progress): the save (`FAST RMX/save/save_0/save.bin`) is the text
`sSavedata` followed by JSON. The button sets every `"unlocked":0` to 1 and `"unlockedVehicles"` to 15, and keeps a
copy of the old save as `save.bin.bak`. Checked in the game: three leagues, ten cups and fifteen vehicles selectable
(`unlocked-vehicles.png`, `launcher-unlock.png`). It needs a save to exist, so the game must have been started once.
Hero Mode stays locked until a cup is won: that check reads cup results, which the button does not fake.

## "Coming soon" box for Online and Local (8 Dec 2026)

Picking Multiplayer > Online Communication now opens a "Coming soon" box (the save-failed notice of `menu.mm`, with
its own words: `menu_coming_soon`, called from `runtime/services/net.c` when the game asks for an internet
connection). After OK, B goes back to the menu (`online-coming-soon.png`). Local Communication shows the same box
with a warning that the game stops responding there and has to be restarted.

## Open items

- The checkered start line has not been seen yet (not in view in the test shots; check on the start grid).
- Motion blur while boosting has not been compared against the console (the test input does not boost).
- The FPS counter sits over the in-game menu bar's first entry when it is in the top left corner.

## v0.2.0: one program

Since v0.2.0 there is one program, `FAST RMX.exe` (`tools/fast_launcher_stub/stub.c`, no `-DDIRECT` build any more): the title screen (PLAY / SETTINGS / QUIT, the state of the game files bottom left), the first-time setup box and the game. `--direct` goes straight into the game (RecompLauncher's Play), `--prepare` is the setup without a window. `FAST RMX Launcher.exe` is gone.
