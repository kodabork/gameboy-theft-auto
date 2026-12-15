#!/bin/sh
# Deterministic frame-rate benchmark: the game clock is fixed (FIXDT) and keys are indexed by
# game update, so every build plays exactly the same drive and only the cost differs.
#   tools/bench.sh [rom]      -> "vblanks per frame: 3:N 4:M ...   -> F fps over 460 frames"
set -e
cd "$(dirname "$0")/.."
# EXTRA_CF="$(tools/bench.sh --hardware-flags)" ./build.sh
route="40:0,2:8,13:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:1,10:0,2:100,13:0,2:100,13:0,2:100,13:0,2:100,13:0,2:100,13:0,2:100,13:0,200:1,40:11,100:1,40:21,200:1,67:11,133:1"
# Use the same ROUTE both when building the test ROM and timing it.
# ROUTE=heights tools/bench.sh --start-flags gives the debug start for EXTRA_CF.
start=
from=314
case "${ROUTE:-standard}" in
    standard) from=60; to=520 ;;
    city) to=410 ;;
    heights) start=-DDEBUG_NMTP=0x14a11; to=390 ;;
    cliffside) start=-DDEBUG_NMTP=0x11b2e; to=390 ;;
    gull) start=-DDEBUG_NMTP=0x1208a; to=500 ;;
    # Additional drives are scored separately from the original 600 frames.
    industrial) start=-DDEBUG_NMTP=0x18521; to=500 ;;
    brookside) start=-DDEBUG_NMTP=0x29965; to=500 ;;
    seaside) start=-DDEBUG_NMTP=0x38ca0; to=500 ;;
    oldtown) start=-DDEBUG_NMTP=0x44083; to=500 ;;
    dusk) start="-DDEBUG_NMTP=0x1208a -DDEBUG_HOUR=19"; to=500 ;;
    night) start=-DDEBUG_HOUR=23; to=500 ;;
    bend)
        start=-DDEBUG_NMTP=0x14a11
        to=480
        route="${route%%,200:1,*},36:1,2:21,13:1,2:21,9:1,2:21,7:1,2:21,7:1,3:21,7:1,3:21,6:1,3:21,6:1,3:21,60:1"
        ;;
    *) echo "Unknown ROUTE" >&2; exit 2 ;;
esac
if [ "${1:-}" = --start-flags ]; then
    echo "$start"
    exit 0
fi
if [ "${1:-}" = --hardware-flags ]; then
    # Controller masks are hexadecimal in gbaprof. Share its script with the cartridge.
    echo "$route" | awk -F, -v start="$start" -v f0="$from" -v f1="$to" '{
        for (i = 1; i <= NF; ++i) {
            split($i, step, ":")
            # FIXDT reads the timer once before the first key poll.
            if (i == 1) step[1]--
            counts = counts sep step[1]
            keys = keys sep "0x" step[2]
            sep = ","
        }
        print start " -DBENCH -DBENCH_F0=" f0 " -DBENCH_F1=" f1 " -DBENCH_N=" counts " -DBENCH_K=" keys
    }'
    exit 0
fi
ROM=${1:-build/steelharbor.gba}
if [ ! -x tools/gbaprof ] || [ tools/gbaprof.c -nt tools/gbaprof ]; then
    gcc -O2 -w -o tools/gbaprof tools/gbaprof.c
fi
FIXDT=819 HIST="$from-$to" tools/gbaprof "$ROM" 45 "$route" |
    awk -v expected="$((to-from))" '
        /^page |^drive |mean busy cycles/ {print}
        /vblanks per frame/ {print; ok = ($(NF-1) == expected)}
        END {if (!ok) {print "Incomplete drive" > "/dev/stderr"; exit 1}}'
