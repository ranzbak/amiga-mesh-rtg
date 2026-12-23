# Mesh

[![build](https://github.com/ranzbak/amiga-mesh-rtg/actions/workflows/build.yml/badge.svg)](https://github.com/ranzbak/amiga-mesh-rtg/actions/workflows/build.yml)

A three minute wireframe demo for the Amiga with a 68040 or 68060 and a
Picasso96 graphics card, made for the OpenAARS Minimig. A 68020 or 68030, with
or without a 68881/68882, and a plain AGA Amiga work too, slower.

**[Play it in your browser](https://ranzbak.github.io/amiga-mesh-rtg/)** (with sound), or run it on an Amiga:
see [Quick start](#quick-start).

![Six moments from the demo: the first friend, the Netherlands, Europe, alone, the globe, everyone together](docs/screenshot.png)

## Introduction

A lonely mesh node in the dunes of The Hague sends a ping. A friend answers,
then the west of the Netherlands, the whole country, Europe and in the end
the globe. On the way it loses everyone, and finds them again.

The picture is white wireframe on black. Colour is kept for emotion and focus.
Everything moves on the beat of a four channel ProTracker module, which starts
light and turns industrial. The lines are anti-aliased and drawn by the CPU;
without FPU on AGA they are plain lines drawn by the blitter.
The code is C, and the picture follows the music: a slow machine drops frames
and stays in sync.

Idea: Ranzbak. Code and music: Kloot.

## Hardware requirements

| part | needed |
|---|---|
| CPU | 68020 or better. Full speed on a 68040 or 68060 with FPU. A 68020 or 68030 with a 68881/68882 has its own copy of the engine: in FS-UAE a 68030 at 28 MHz with a 68882 shows 1.4 to 4.6 frames a second on AGA. Without FPU Mesh does its sums in integers and on AGA the blitter draws the lines into 4 bitplanes: 1.8 to 7.1 frames a second on a 68030 at 28 MHz in FS-UAE, 2.4 to 10.4 with `LOWDETAIL`. How fast a real 68030 at 50 MHz is has not been measured: FS-UAE barely speeds up past 28 MHz |
| Graphics | a card or core with Picasso96, and a 640x480 mode in 8 bit (1280x720 for `HIRES`); without one, the AGA chipset at 320x256 (320x200 on NTSC) |
| Chip RAM | free: 280 KB with Picasso96 (the music), 400 KB on AGA without FPU, 520 KB on AGA with FPU (the music and three screens) |
| Other RAM | about 2 MB free with Picasso96, 1.7 MB on AGA; the packed Mesh (in `Mesh.zip` and on `Mesh.adf`) takes 2.2 MB while it unpacks. So it needs fast RAM: on an A1200 with only its 2 MB of chip RAM Mesh stops with a message (tried in FS-UAE) |
| Kickstart | 3.0 or newer |

It was written for the OpenAARS Minimig, an FPGA Amiga with a 68040 core and
its own RTG display, and runs there in sync with the music. It also runs in
FS-UAE, with an emulated 68040 and its Picasso96 card (`uaegfx`).

## Quick start

1. Get `Mesh.zip` from the [releases](https://github.com/ranzbak/amiga-mesh-rtg/releases),
   or make it with `make dist` (see [Build](#build)).
2. Unpack it on the Amiga, for instance with UnZip from Aminet.
3. Open the `Mesh` drawer and double-click the icon.

Or boot `Mesh.adf` (also on the releases page, or `make Mesh.adf`): write it to
a floppy, or put it in an emulator's drive. Mesh starts by itself; loading and
unpacking take about 85 s on a 68030 at 28 MHz, while the screen flickers.

ESC, F10, a mouse button or CTRL-C ends the demo. From a Shell it has options:

    Mesh [HIRES] [STATS] [FROM <pattern>] [NOFPU] [AGA] [LOOP] [OSAGA] [LOWDETAIL]

| option | meaning |
|---|---|
| (none) | 640x480, 8 bit |
| `HIRES` | 1280x720, 8 bit |
| `STATS` | print the frame rate of every pattern at the end, the engine, and the milliseconds a frame spends in the scene, the copy to the screen, the palette and the page flip |
| `FROM n` | start at pattern n (0-24; a pattern is 7.68 s) |
| `NOFPU` | use the engine for a CPU without FPU |
| `AGA` | use the AGA chipset, also when Picasso96 is there |
| `LOOP` | play the demo again and again, until it is ended |
| `OSAGA` | on AGA, leave the system running (by default Mesh takes the machine over while it plays and gives it back at the end) |
| `LOWDETAIL` | without FPU: draw about half the lines (coarser outlines, rims, waves, mills, links and figures, the nodes without back faces, names only while new), for about 40 % more frames |

## Build

On Linux, with the compiler of the "Amiga C/C++ Compile, Debug & Profile"
extension for VSCode:

    sudo apt install make gcc python3 python3-numpy python3-scipy python3-pil python3-contourpy librsvg2-bin ffmpeg zip
    code --install-extension BartmanAbyss.amiga-debug
    git clone https://github.com/ranzbak/amiga-mesh-rtg.git
    cd amiga-mesh-rtg
    make                    # Mesh, the Amiga program
    make dist               # Mesh.zip, the release: Mesh (packed), its icons and Mesh.readme
    make Mesh.adf           # the bootable floppy with the packed Mesh
    make test               # checks on the PC
    make preview            # build/mesh.mp4, the whole demo with its music
    make -B preview SIZE="1280 720"

The demo for a web page needs clang 19 or newer with its `wasm-ld`:

    sudo apt install clang lld
    make web                # html/mesh.js, the engine and the music as WebAssembly

`html/` is then complete: copy `index.html` and `mesh.js` to any web server, or
open `index.html` from the disk. `make web CLANG=clang-21` picks another clang.
Commit `html/mesh.js` after a change to the demo: `.github/workflows/pages.yml`
publishes `html/` on GitHub Pages at every push to main.

Another place for the compiler: `make TOOLS=/path/to/bin/linux` (the folder
with `elf2hunk` and `opt/`). ffmpeg must have libopenmpt, as Ubuntu's has.

`make dist` and `make Mesh.adf` pack Mesh with Shrinkler, and the floppy is made
with `xdftool` from amitools. Both once, from the `amiga-mesh-rtg` folder:

    sudo apt install g++ pipx
    git clone https://github.com/askeksa/Shrinkler.git ../Shrinkler
    git -C ../Shrinkler checkout 17cff11
    make -C ../Shrinkler
    pipx install amitools==0.10.2          # xdftool in ~/.local/bin
    make SHRINKLER=../Shrinkler/build/native/Shrinkler dist Mesh.adf

The packed Mesh must stay under 800 KB (it is about 550 KB); the build stops
if it is not.

GitHub Actions (`.github/workflows/build.yml`) builds `Mesh.zip` and `Mesh.adf`
with the same compiler and tools on every push; the badge at the top shows
whether main builds. A tag that starts with `v` also publishes both on the
releases page:

    git tag v1.1
    git push origin v1.1

## Change

- `music/mkmod.py`: every sample and note. It writes `music/mesh.mod`, which
  opens in any ProTracker.
- `src/scene.c`: the story. `K` is the camera path, `N` the nodes and when they
  join, `L` the links, `G` the camera path over the globe, `C` the credits; all
  times are in patterns. `K` and `C` use the clock `P`, `N`, `L` and `G` use `R`, see `docs/design.md`.
- `beast`, `zoo()`, `rocket()` and `landmarks()` in `src/scene.c`: what lives and flies on the globe, and the
  landmarks on the maps of the Netherlands and Europe.
- `art/` and `tools/mklogos.py`: the logos of the shout outs, traced into strokes
  in `src/logos.h`. `art/SOURCES.md` says where they come from.
- `tools/mkmap.py`: the coastlines in `src/map.h`, from Natural Earth (public
  domain, downloaded once into `build/`).
- `docs/design.md`: why it is built this way.

## Credits of others

The logos in the shout outs belong to their groups, `art/SOURCES.md` lists
them. The coastlines come from [Natural Earth](https://www.naturalearthdata.com)
(public domain).
