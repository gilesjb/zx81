#!/bin/sh
# Print the T-states one step of Swerve logic costs on the Z80.
set -e
cd "$(dirname "$0")/.."
mkdir -p build/test
ticks() {
    zcc +test -Isrc -DWORK=$1 -o build/test/bench$1.bin test/bench.c
    z88dk-ticks build/test/bench$1.bin | sed -n 's/^Ticks: //p'
}
t0=$(ticks 0)
t1=$(ticks 1)
echo "logic per step: $(( (t1 - t0) / 100 )) T-states"
