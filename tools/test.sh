#!/bin/bash
# Checks on the PC, in parallel: every 7th frame at both sizes with the address
# and undefined-behaviour sanitizers (and no pixel outside a flagged cell), and
# the player against libopenmpt, the xfloat of the copy without FPU (its operators
# against double, its frames, without anti-aliasing, against the float ones), and the AGA size with its
# chunky to planar, the blitter's lines (layer_test) and the AGA layers at the NTSC size; the PC's tables of the copy without FPU against the float scene.
cd "$(dirname "$0")/.." && mkdir -p build || exit 1
gcc -O1 -g -DHOST -ffast-math -fsingle-precision-constant -fsanitize=address,undefined -fno-sanitize-recover \
    src/{host,gfx,scene,player}.c -lm -o build/host_san || exit 1
make -s build/pre_test build/fix_test && build/pre_test music/mesh.mod > build/t4 && echo "tables: ok" && build/fix_test > build/t5 &&
  echo "integer projection: ok" || { cat build/t4 build/t5; echo "tables or integer projection FAILED"; exit 1; }
build/host_san music/mesh.mod 640 480 0 99999 7 > /dev/null 2> build/t1 & a=$!
build/host_san music/mesh.mod 1280 720 3 99999 21 > /dev/null 2> build/t2 & b=$!
( build/host music/mesh.mod audio > build/own.raw &&
  ffmpeg -loglevel error -y -f libopenmpt -i music/mesh.mod -f s16le -ar 48000 build/ref.raw &&
  python3 tools/cmpaudio.py build/own.raw build/ref.raw ) & c=$!
( g++ -O2 -DHOST -DSOFT -x c++ -std=gnu++20 -fno-exceptions -fno-rtti tools/xfloat_test.c src/gfx.c -o build/xfloat_test &&
  build/xfloat_test && make -s build/host_xf && MESH_RAW=1 build/host music/mesh.mod 320 256 0 99999 97 > build/f.pgms 2>/dev/null &&
  MESH_RAW=1 build/host_xf music/mesh.mod 320 256 0 99999 97 > build/x.pgms 2>/dev/null && python3 tools/cmpframes.py --noaa build/f.pgms build/x.pgms &&
  gcc -O1 tools/layer_test.c src/layers.c -o build/layer_test && build/layer_test &&
  MESH_LAYERS=1 build/host_xf music/mesh.mod 320 200 0 99999 97 > /dev/null 2> build/t6 && echo "AGA layers at 320x200: ok" &&
  gcc -O2 tools/c2p_test.c -o build/c2p_test && build/c2p_test &&
  build/host_san music/mesh.mod 320 256 5 99999 21 > /dev/null 2> build/t3 && echo "320x256 frames: ok" ) & d=$!
rc=0
wait $a && echo "640x480 frames: ok"  || { echo "640x480 FAILED"; tail -3 build/t1; rc=1; }
wait $b && echo "1280x720 frames: ok" || { echo "1280x720 FAILED"; tail -3 build/t2; rc=1; }
wait $c || { echo "player FAILED"; rc=1; }
wait $d || { echo "xfloat, c2p or 320x256 FAILED"; tail -3 build/t3; rc=1; }
exit $rc
