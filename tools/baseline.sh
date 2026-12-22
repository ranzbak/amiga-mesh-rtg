#!/bin/bash
# baseline.sh [check]: the FPU copies must not change. Builds, then stores (or with check: compares)
# the md5 of the PC float frames and the disassembly of the 68881 copy. Exit 1 on any difference.
cd "$(dirname "$0")/.." && mkdir -p build/baseline || exit 1
nice -n 19 make -s -j2 build/host build/f881.o || exit 1
md5=$(build/host music/mesh.mod 320 256 0 99999 97 2>/dev/null | md5sum | cut -d' ' -f1)
tools=$(ls -d ~/.vscode/extensions/bartmanabyss.amiga-debug-*/bin/linux | tail -1)
"${TOOLS:-$tools}"/opt/bin/m68k-amiga-elf-objdump -d build/f881.o | tail -n +3 > build/baseline/f881.now
if [ "$1" != check ]; then
	echo "$md5" > build/baseline/fpu.md5; mv build/baseline/f881.now build/baseline/f881.dis
	echo "baseline: fpu $md5, f881 $(wc -l < build/baseline/f881.dis) lines"; exit 0
fi
rc=0
[ "$md5" = "$(cat build/baseline/fpu.md5)" ] || { echo "FPU frames differ: $md5"; rc=1; }
cmp -s build/baseline/f881.now build/baseline/f881.dis || { echo "68881 copy differs"; rc=1; }
[ $rc = 0 ] && echo ok
exit $rc
