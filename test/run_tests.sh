#!/bin/sh
# Run the Swerve logic tests on the host and on the Z80 (z88dk-ticks).
# Both must pass; the Z80 run is the authoritative one (16-bit int).
# z88dk-ticks exits 0 when it hits its cycle limit, so success is judged
# by the "ALL PASS" line, not only by the exit code.
set -e
cd "$(dirname "$0")/.."
mkdir -p build/test

echo "== host =="
cc -std=c99 -Wall -Wextra -Werror -Wno-unused-function -Isrc \
   -o build/test/swerve_test_host test/swerve_test.c
./build/test/swerve_test_host | tee build/test/host.out
grep -q '^ALL PASS$' build/test/host.out

echo "== z80 =="
zcc +test -Isrc -o build/test/swerve_test.bin test/swerve_test.c
z88dk-ticks -counter 4000000000 build/test/swerve_test.bin | tee build/test/z80.out
grep -q '^ALL PASS$' build/test/z80.out
echo "== tests OK =="
