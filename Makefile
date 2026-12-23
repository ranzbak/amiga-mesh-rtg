# The Bartman/Abyss "Amiga C/C++" VSCode extension brings the compiler.
TOOLS  ?= $(lastword $(wildcard $(HOME)/.vscode/extensions/bartmanabyss.amiga-debug-*/bin/linux))
CROSS   = $(TOOLS)/opt/bin/m68k-amiga-elf-
SRC     = src/amiga.c src/gfx.c src/scene.c src/player.c
HDR     = $(sort $(wildcard src/*.h) src/logos.h src/map.h)
FLAGS   = -Ofast -fsingle-precision-constant -Wall -Wextra
M68K    = -nostdlib -fomit-frame-pointer -fno-tree-loop-distribute-patterns \
          -Wno-pointer-sign -Wno-volatile-register-var -Wno-unused-parameter -Wno-array-bounds
SIZE   ?= 640 480

all: Mesh Mesh.info

Mesh.info: tools/mkicon.py | build
	python3 $<

Mesh: build/mesh.elf
	$(TOOLS)/elf2hunk $< $@ > /dev/null

FPU     = -m68040 -mhard-float
SOFT    = -m68020 -msoft-float -DSOFT
F881    = -m68030 -m68881 -DF881
XX      = -x c++ -std=gnu++20 -fno-exceptions -fno-rtti -Wno-extra

build/mesh.elf: $(SRC) $(HDR) music/mesh.mod build/soft.o build/f881.o build/blit.o build/layers.o | build
	$(CROSS)gcc $(FLAGS) $(FPU) $(M68K) -g -flto -flto-partition=one -fwhole-program -Wl,--emit-relocs,-Ttext=0,-Map=build/mesh.map $(SRC) build/soft.o build/f881.o build/blit.o build/layers.o -o $@

# the blitter path of the copy without FPU (AGA): 68020 code, no FPU, no runtime library
build/blit.o build/layers.o: build/%.o: src/%.c $(HDR) | build
	$(CROSS)gcc $(FLAGS) -m68020 -msoft-float $(M68K) -g -c $< -o $@
	@! $(CROSS)objdump -t $@ | grep -E '\*UND\*.* __' || { echo "$@ calls the runtime library"; rm $@; false; }

# the scene for a 68030 or 68020 with a 68881/68882: no fsadd and friends there, and its fintrz traps on a 68040
build/f881.o: build/f881-gfx.o build/f881-scene.o
	$(CROSS)gcc $(FLAGS) $(F881) $(M68K) -g -flto-partition=one -fwhole-program -r -flinker-output=nolto-rel $^ -o $@
	@! $(CROSS)objdump -t $@ | grep -E '\*UND\*.* __' || { echo "$@ calls the runtime library"; rm $@; false; }

# the scene once more, for a CPU without FPU: as C++ with xfloat for float (src/xfloat.h); only the
# ENTRY functions stay global, and it may call nothing from a runtime library: there is none
build/soft.o: build/soft-gfx.o build/soft-scene.o build/soft-pre.o
	$(CROSS)gcc $(FLAGS) $(SOFT) $(M68K) -g -flto-partition=one -fwhole-program -r -flinker-output=nolto-rel $^ -o $@
	@! $(CROSS)objdump -t $@ | grep -E '\*UND\*.* __' || { echo "$@ calls the runtime library"; rm $@; false; }
build/f881-%.o: src/%.c $(HDR) | build
	$(CROSS)gcc $(FLAGS) $(F881) $(M68K) -g -flto -c $< -o $@
build/soft-%.o: src/%.c $(HDR) | build
	$(CROSS)gcc $(FLAGS) $(SOFT) $(XX) $(filter-out -Wno-pointer-sign,$(M68K)) -g -flto -c $< -o $@
build/soft-pre.o: build/pre.c $(HDR)
	$(CROSS)gcc $(FLAGS) $(SOFT) $(XX) $(filter-out -Wno-pointer-sign,$(M68K)) -Isrc -g -flto -c $< -o $@

# the tables of the copy without FPU (src/pre.h), from the float scene on the PC
PRE     = src/gfx.c src/scene.c src/player.c
build/precalc: tools/precalc.c $(PRE) $(HDR) | build
	gcc -O2 -g -DHOST -DPRECALC -ffast-math -fsingle-precision-constant -Wall -Wextra tools/precalc.c $(PRE) -lm -o $@
build/pre.c: build/precalc music/mesh.mod
	build/precalc music/mesh.mod > $@.tmp && mv $@.tmp $@
build/fix_test: tools/fix_test.c build/pre.c src/gfx.c $(HDR)
	g++ -O2 -g -DHOST -DSOFT $(XX) -Isrc tools/fix_test.c src/gfx.c build/pre.c -o $@
build/pre_test: tools/pre_test.c build/pre.c $(PRE) $(HDR)
	gcc -O2 -g -DHOST -DPRECALC -ffast-math -fsingle-precision-constant -Wall -Wextra -Isrc tools/pre_test.c $(PRE) build/pre.c -lm -o $@

src/logos.h: tools/mklogos.py $(wildcard art/*)
	python3 $<

src/map.h: tools/mkmap.py
	mkdir -p build; python3 $<

music/mesh.mod: music/mkmod.py
	python3 $< $@

build/host: src/host.c src/gfx.c src/scene.c src/player.c $(HDR) | build
	gcc -O2 -g -DHOST -ffast-math -fsingle-precision-constant -Wall -Wextra $(filter %.c,$^) -lm -o $@
# the same with the engine of the copy without FPU
build/host_xf: src/host.c src/gfx.c src/scene.c src/player.c src/layers.c build/pre.c $(HDR) | build
	g++ -O2 -g -DHOST -DSOFT $(XX) -c src/gfx.c -o build/xf-gfx.o && g++ -O2 -g -DHOST -DSOFT $(XX) -c src/scene.c -o build/xf-scene.o
	g++ -O2 -g -DHOST -DSOFT $(XX) -Isrc -c build/pre.c -o build/xf-pre.o
	gcc -O2 -g -DHOST -DXF -ffast-math -fsingle-precision-constant src/host.c src/player.c src/layers.c build/xf-gfx.o build/xf-scene.o build/xf-pre.o -lm -o $@

# the whole demo as a film, with the music
preview: build/mesh.mp4
build/mesh.mp4: build/host music/mesh.mod
	build/host music/mesh.mod $(SIZE) 0 99999 1 2> build/stats.txt | ffmpeg -loglevel error -y \
	  -f image2pipe -framerate 50 -c:v ppm -i - -f libopenmpt -i music/mesh.mod \
	  -c:v libx264 -threads 2 -preset veryfast -crf 17 -pix_fmt yuv420p -c:a aac -b:a 192k -shortest $@

# the AGA copy without FPU as the blitter draws it (the PC model of src/layers.c), doubled to 640x512
layers: build/layers.mp4
build/layers.mp4: build/host_xf music/mesh.mod
	MESH_LAYERS=1 build/host_xf music/mesh.mod 320 256 0 99999 1 2> build/layers.txt | ffmpeg -loglevel error -y \
	  -f image2pipe -framerate 50 -c:v ppm -i - -f libopenmpt -i music/mesh.mod -vf scale=640:512:flags=neighbor \
	  -c:v libx264 -threads 2 -preset veryfast -crf 17 -pix_fmt yuv420p -c:a aac -b:a 192k -shortest $@

# the demo for a web page: html/ is complete, copy it to a web server. Needs clang 19 or newer and wasm-ld
CLANG  ?= clang
web: html/mesh.js
html/mesh.js: src/web.c src/gfx.c src/scene.c src/player.c music/mesh.mod $(HDR) | build
	$(CLANG) --target=wasm32 -std=c2x -O3 -ffast-math -mbulk-memory -nostdlib -ffreestanding -Wno-attributes \
	  -Wl,--no-entry -Wl,-z,stack-size=1048576 $(filter %.c,$^) -o build/mesh.wasm
	(printf 'const MESH_WASM = "'; base64 -w0 build/mesh.wasm; echo '";') > $@.tmp && mv $@.tmp $@

# packed with Shrinkler (askeksa/Shrinkler 17cff11): it takes the command line (-c), merges the hunks (-h)
# and flashes the background (-f DFF180) while it unpacks; it must fit a floppy with room to spare
SHRINKLER ?= Shrinkler
XDFTOOL   ?= xdftool
Mesh.packed: Mesh | build
	$(SHRINKLER) -c -h -3 -p -f DFF180 Mesh $@ > build/shrinkler.log
	@s=$$(stat -c %s $@); echo "Mesh $$(stat -c %s Mesh) bytes, Mesh.packed $$s bytes"; \
	  [ $$s -le 819200 ] || { echo "Mesh.packed is over 800 KB"; rm -f $@; false; }

# the floppy: FFS, bootable, its Startup-Sequence starts Mesh
Mesh.adf: Mesh.packed | build
	echo Mesh > build/Startup-Sequence
	rm -f $@; $(XDFTOOL) $@ format Mesh ffs + boot install + makedir S + write build/Startup-Sequence S/Startup-Sequence + write Mesh.packed Mesh
	@echo "Mesh.adf $$(stat -c %s $@) bytes"

# the release: a drawer with its icon and the packed Mesh, for Workbench; the release also has Mesh.adf
dist: Mesh.zip
Mesh.zip: Mesh.packed Mesh.info Mesh.readme
	rm -rf build/dist $@; mkdir -p build/dist/Mesh
	cp Mesh.packed build/dist/Mesh/Mesh; cp Mesh.info Mesh.readme build/dist/Mesh; cp build/Drawer.info build/dist/Mesh.info
	cd build/dist && zip -qrX9 ../../$@ Mesh.info Mesh

test: build/host music/mesh.mod
	tools/test.sh

build:
	mkdir -p $@
clean:
	rm -rf build Mesh Mesh.info Mesh.zip Mesh.packed Mesh.adf
.PHONY: all web preview layers dist test clean
