#!/bin/sh
# Deterministic frame-rate benchmark: the game clock is fixed (FIXDT) and keys are indexed by
# displayed frame, so every build plays exactly the same drive and only the cost differs.
#   tools/bench.sh [rom]      -> "vblanks per frame: 3:N 4:M ...   -> F fps over 460 frames"
cd "$(dirname "$0")/.."
# EXTRA_CF="$(tools/bench.sh --hardware-flags)" ./build.sh
route="40:0,2:8,13:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:100,13:0,2:100,13:0,2:100,13:0,2:100,13:0,2:100,13:0,2:100,13:0,200:1,40:11,100:1,40:21,200:1,67:11,133:1"
if [ "${1:-}" = --hardware-flags ]; then
    # Controller masks are hexadecimal in gbaprof. Share its script with the cartridge.
    echo "$route" | awk -F, '{
        for (i = 1; i <= NF; ++i) {
            split($i, step, ":")
            counts = counts sep step[1]
            keys = keys sep "0x" step[2]
            sep = ","
        }
        print "-DBENCH -DBENCH_F0=60 -DBENCH_F1=520 -DBENCH_N=" counts " -DBENCH_K=" keys
    }'
    exit 0
fi
ROM=${1:-build/steelharbor.gba}
[ -x tools/gbaprof ] || gcc -O2 -w -o tools/gbaprof tools/gbaprof.c
FIXDT=819 HIST=60-520 tools/gbaprof "$ROM" 45 "$route" | grep -E "vblanks per frame|mean busy cycles"
