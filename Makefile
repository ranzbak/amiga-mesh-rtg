# The Bartman/Abyss "Amiga C/C++" VSCode extension brings the compiler.
TOOLS  ?= $(lastword $(wildcard $(HOME)/.vscode/extensions/bartmanabyss.amiga-debug-*/bin/linux))
CROSS   = $(TOOLS)/opt/bin/m68k-amiga-elf-
SRC     = src/amiga.c src/gfx.c src/scene.c src/player.c
HDR     = $(sort $(wildcard src/*.h) src/logos.h src/map.h)
FLAGS   = -Ofast -fsingle-precision-constant -Wall -Wextra
M68K    = -m68040 -mhard-float -nostdlib -fomit-frame-pointer -fno-tree-loop-distribute-patterns \
          -Wno-pointer-sign -Wno-volatile-register-var -Wno-unused-parameter -Wno-array-bounds
SIZE   ?= 640 480

all: Mesh Mesh.info

Mesh.info: tools/mkicon.py | build
	python3 $<

Mesh: build/mesh.elf
	$(TOOLS)/elf2hunk $< $@ > /dev/null

build/mesh.elf: $(SRC) $(HDR) music/mesh.mod | build
	$(CROSS)gcc $(FLAGS) $(M68K) -g -flto -flto-partition=one -fwhole-program -Wl,--emit-relocs,-Ttext=0,-Map=build/mesh.map $(SRC) -o $@

src/logos.h: tools/mklogos.py $(wildcard art/*)
	python3 $<

src/map.h: tools/mkmap.py
	mkdir -p build; python3 $<

music/mesh.mod: music/mkmod.py
	python3 $< $@

build/host: src/host.c src/gfx.c src/scene.c src/player.c $(HDR) | build
	gcc -O2 -g -DHOST -ffast-math -fsingle-precision-constant -Wall -Wextra $(filter %.c,$^) -lm -o $@

# the whole demo as a film, with the music
preview: build/mesh.mp4
build/mesh.mp4: build/host music/mesh.mod
	build/host music/mesh.mod $(SIZE) 0 99999 1 2> build/stats.txt | ffmpeg -loglevel error -y \
	  -f image2pipe -framerate 50 -c:v ppm -i - -f libopenmpt -i music/mesh.mod \
	  -c:v libx264 -threads 2 -preset veryfast -crf 17 -pix_fmt yuv420p -c:a aac -b:a 192k -shortest $@

# the release: a drawer with its icon, for Workbench
dist: Mesh.zip
Mesh.zip: Mesh Mesh.info Mesh.readme
	rm -rf build/dist $@; mkdir -p build/dist/Mesh
	cp Mesh Mesh.info Mesh.readme build/dist/Mesh; cp build/Drawer.info build/dist/Mesh.info
	cd build/dist && zip -qrX9 ../../$@ Mesh.info Mesh

test: build/host music/mesh.mod
	tools/test.sh

build:
	mkdir -p $@
clean:
	rm -rf build Mesh Mesh.info Mesh.zip
.PHONY: all preview dist test clean
