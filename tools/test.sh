#!/bin/bash
# Checks on the PC, in parallel: every 7th frame at both sizes with the address
# and undefined-behaviour sanitizers (and no pixel outside a flagged cell), and
# the player against libopenmpt.
cd "$(dirname "$0")/.." && mkdir -p build || exit 1
gcc -O1 -g -DHOST -ffast-math -fsingle-precision-constant -fsanitize=address,undefined -fno-sanitize-recover \
    src/{host,gfx,scene,player}.c -lm -o build/host_san || exit 1
build/host_san music/mesh.mod 640 480 0 99999 7 > /dev/null 2> build/t1 & a=$!
build/host_san music/mesh.mod 1280 720 3 99999 21 > /dev/null 2> build/t2 & b=$!
( build/host music/mesh.mod audio > build/own.raw &&
  ffmpeg -loglevel error -y -f libopenmpt -i music/mesh.mod -f s16le -ar 48000 build/ref.raw &&
  python3 tools/cmpaudio.py build/own.raw build/ref.raw ) & c=$!
rc=0
wait $a && echo "640x480 frames: ok"  || { echo "640x480 FAILED"; tail -3 build/t1; rc=1; }
wait $b && echo "1280x720 frames: ok" || { echo "1280x720 FAILED"; tail -3 build/t2; rc=1; }
wait $c || { echo "player FAILED"; rc=1; }
exit $rc
