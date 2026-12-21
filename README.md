# Mesh

A three minute wireframe demo for the Amiga with a 68040 or 68060 and a
Picasso96 graphics card, made for the OpenAARS Minimig.

![Six moments from the demo: the first friend, the Netherlands, Europe, alone, the globe, everyone together](docs/screenshot.png)

## Introduction

A lonely mesh node in the dunes of The Hague sends a ping. A friend answers,
then the west of the Netherlands, the whole country, Europe and in the end
the globe. On the way it loses everyone, and finds them again.

The picture is white wireframe on black. Colour is kept for emotion and focus.
Everything moves on the beat of a four channel ProTracker module, which starts
light and turns industrial. The lines are anti-aliased and drawn by the CPU.
The code is C, and the picture follows the music: a slow machine drops frames
and stays in sync.

Idea: Ranzbak. Code and music: Kloot.

## Hardware requirements

| part | needed |
|---|---|
| CPU | 68040 or 68060 with FPU |
| Graphics | a card or core with Picasso96, and a 640x480 mode in 8 bit (1280x720 for `HIRES`) |
| Chip RAM | 280 KB free, for the music |
| Kickstart | 3.0 or newer |

It was written for the OpenAARS Minimig, an FPGA Amiga with a 68040 core and
its own RTG display. So far it is tested in FS-UAE, with an emulated 68040 and
its Picasso96 card (`uaegfx`).

## Quick start

1. Get `Mesh.zip` from the [releases](https://github.com/ranzbak/amiga-mesh-rtg/releases),
   or make it with `make dist` (see [Build](#build)).
2. Unpack it on the Amiga, for instance with UnZip from Aminet.
3. Open the `Mesh` drawer and double-click the icon.

ESC, a mouse button or CTRL-C ends the demo. From a Shell it has options:

    Mesh [HIRES] [STATS] [FROM <pattern>]

| option | meaning |
|---|---|
| (none) | 640x480, 8 bit |
| `HIRES` | 1280x720, 8 bit |
| `STATS` | print the frame rate of every pattern at the end |
| `FROM n` | start at pattern n (0-24; a pattern is 7.68 s) |

## Build

On Linux, with the compiler of the "Amiga C/C++ Compile, Debug & Profile"
extension for VSCode:

    sudo apt install make gcc python3 python3-numpy python3-scipy python3-pil python3-contourpy librsvg2-bin ffmpeg zip
    code --install-extension BartmanAbyss.amiga-debug
    git clone https://github.com/ranzbak/amiga-mesh-rtg.git
    cd amiga-mesh-rtg
    make                    # Mesh, the Amiga program
    make dist               # Mesh.zip, the release: Mesh, its icons and Mesh.readme
    make test               # checks on the PC
    make preview            # build/mesh.mp4, the whole demo with its music
    make -B preview SIZE="1280 720"

Another place for the compiler: `make TOOLS=/path/to/bin/linux` (the folder
with `elf2hunk` and `opt/`). ffmpeg must have libopenmpt, as Ubuntu's has.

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
