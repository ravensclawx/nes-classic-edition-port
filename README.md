# nes-classic-edition-port

An unofficial, from-scratch reimplementation of the runtime behind the NES
Classic Edition's home menu, in C++ and SDL2. It runs the console's **own**
menu (its Lua scripts, scenes, fonts, sounds and artwork) loaded at runtime
from a firmware dump you make from your own console. NES games run through a
libretro core.

It builds for:

- **Desktop Linux**: runs the firmware's LuaJIT 2.0 bytecode directly.
- **Nintendo Switch homebrew** (`.nro`): runs on LuaJIT 2.1's ARM64
  interpreter, with the FCEUmm core linked in.

> **No Nintendo files are in this repository**, and none are put in the build
> output. You need your own NES Classic and your own dump of its firmware. Don't
> share your dump, or anything made from it.

## What works

- The whole menu: boot, the home row, sorting, suspend points (four per game,
  with thumbnails), Super Play demos, display modes (4:3, pixel perfect, CRT
  filter), language, options, and the open-source licences page.
- Games through libretro, with in-game Reset back to the menu just like the
  console (save a suspend point, or go straight back).
- Battery saves, suspend points and play time, kept between launches.
- Two-player games on two controllers, plus the keyboard for player 1.

## Your firmware dump

Extract your console's root filesystem into `reference/rootfs`. The menu lives
at `reference/rootfs/usr/share/clover-ui` and the games at
`reference/rootfs/usr/share/games/nes/kachikachi`. `reference/` is in
`.gitignore`.

The Switch build (and a LuaJIT 2.1 desktop build) can't load LuaJIT 2.0
bytecode, so they run Lua **sources** instead. Decompile the menu's scripts
with [luajit-decompiler-v2](https://github.com/marsinator358/luajit-decompiler-v2),
keeping the folder layout:

```sh
R=reference/rootfs/usr/share/clover-ui/resources
D=reference/decompiled
find "$R" -name '*.lua' | while read -r f; do
  o="$D/${f#"$R"/}"; mkdir -p "$(dirname "$o")"; ljdec "$f" "$o"
done
```

## Desktop

You need CMake ≥ 3.24, a C++20 compiler, pkg-config, SDL2 and a libretro NES
core. The default core is Mesen (`/usr/lib/libretro/mesen_libretro.so`). Any
NES core works with `--core`.

```sh
cd engine
cmake -S . -B build
make -C build -j"$(nproc)"
./build/clover-nes
```

Options:

| Option | |
|---|---|
| `--rootfs DIR` | firmware root (default `reference/rootfs`, or `$CLOVER_NES_ROOTFS`) |
| `--data DIR` | saves and settings (default `~/.local/share/clover-nes`) |
| `--scripts DIR` | run the menu from Lua sources in `DIR` |
| `--core FILE` | libretro NES core |
| `--fullscreen` | start fullscreen (F11 toggles) |

`--record OUT.mp4 --timeline FILE` renders every frame at a fixed 60 fps
into ffmpeg, driven by a timeline of `FRAME BUTTON [FRAMES]` lines and an
`end FRAME` line. The frame count runs across the menu and games alike. It's
handy for capturing footage.

To build against the system's LuaJIT 2.1 instead (the same script path as the
Switch, handy for testing it), add `-DCLOVER_LUAJIT21=ON` and use a separate
build folder.

**Keyboard:** arrows, Enter/Z (A), Backspace/X (B), Tab (Select), Esc (Start).
**In a game:** Guide/Home or F1, or hold Select + Start for a second, is the
Reset button.

## Nintendo Switch

The build runs inside devkitPro's container, so nothing is installed on your
machine:

```sh
podman run --rm -v "$PWD":/w:Z -w /w docker.io/devkitpro/devkita64 switch/build.sh
switch/stage.sh
```

`build.sh` fetches LuaJIT 2.1 and FCEUmm at pinned commits, builds them, and
produces `engine/build-switch/clover-nes.nro`. `stage.sh` lays out the SD card
in `switch/sd/` from your dump:

```
sdmc:/switch/clover-nes/
  clover-nes.nro
  rootfs/       your firmware files (menu, games, licences)
  decompiled/   the decompiled menu scripts
  data/         saves, settings and log.txt
```

Copy `switch/sd/` to the root of the SD card of a Switch that runs homebrew. On
an emulator such as Eden, put it in the emulator's `sdmc` folder. Run it from
the Homebrew Menu.

**In a game:** hold **Minus + Plus** for a second to Reset. The Home button
belongs to the system.

## Layout

```
engine/src/clover/    the menu runtime: scenes, rendering, text, sound, Lua bindings
engine/src/platform/  SDL2 renderer, audio and input
engine/src/mcp/       the console's game launcher: title list, game loop, suspend points
engine/src/emu/       libretro frontend (dlopen on desktop, static on Switch)
switch/               Switch build and SD card staging
```

## Third-party code

- [LuaJIT](https://luajit.org) 2.0 (vendored in `engine/third_party/luajit`) and
  2.1, MIT licence.
- [libretro](https://www.libretro.com) API header, MIT licence.
- [FCEUmm](https://github.com/libretro/libretro-fceumm), GPL-2.0, linked into the
  Switch build.
- [nlohmann/json](https://github.com/nlohmann/json) and
  [stb](https://github.com/nothings/stb), fetched by CMake.
- [SDL2](https://libsdl.org), zlib licence.

## Licence

GPL-2.0-or-later (see `LICENSE`). The Switch build links FCEUmm, which is
GPL-2.0.

## Legal

This is an independent project and is not affiliated with or endorsed by
Nintendo. "Nintendo", "NES" and "Nintendo Switch" are trademarks of Nintendo.
No Nintendo code, scripts or assets are in this repository.
