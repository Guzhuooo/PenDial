#!/usr/bin/env bash
set -euo pipefail
mkdir -p build
gcc -std=c11 -Wall -Wextra -Werror test/cpu.c native/cpu.c -o build/cpu-test
(cd "$(mktemp -d)"; "$OLDPWD/build/cpu-test")
g++ -std=c++17 -Wall -Wextra test/input.cpp -o build/input-test
build/input-test
g++ -std=c++17 -Wall -Wextra test/screenshot.cpp -o build/screenshot-test
(cd "$(mktemp -d)"; "$OLDPWD/build/screenshot-test")
g++ -std=c++17 -Wall -Wextra test/policy.cpp -o build/policy-test
build/policy-test
aarch64-linux-gnu-gcc -Os -Wall -Wextra -c native/cpu.c -o build/cpu.o
aarch64-linux-gnu-g++ -std=c++17 -Os -Wall -Wextra native/*.cpp build/cpu.o -o build/pendial
aarch64-linux-gnu-strip build/pendial
file build/pendial
readelf -h build/pendial | grep AArch64
readelf -l build/pendial | grep '/lib/ld-linux-aarch64.so.1'
readelf -d build/pendial | grep NEEDED
aarch64-linux-gnu-nm -D build/pendial
sha256sum build/pendial
