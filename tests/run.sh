#!/bin/bash
# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
# Builds and runs the tests on what build.sh left in a folder: tests/run.sh <folder>
# TEST_CASES sets how many cases each property tries, PROPERTY_SEED where they start and TESTS_BUILD where to build.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
work=$(realpath "$1")
build=${TESTS_BUILD:-$work/tests}
jobs=${JOBS:-$(nproc)}
mkdir -p "$build"
library() { # name, folder that already holds it
	if [ -n "$2" ]; then echo "$2"; return; fi
	pin() { python3 -c 'import json, sys; print(json.load(open(sys.argv[1]))[sys.argv[2]][sys.argv[3]])' "$root/pins.json" "$@"; }
	[ -d "$build/$1/.git" ] || git clone -q "https://github.com/$(pin "$1" owner)/$(pin "$1" repo).git" "$build/$1"
	git -C "$build/$1" checkout -q "$(pin "$1" rev)"
	echo "$build/$1"
}
witness=$(library witness "${WITNESS:-}")
doctest=$(library doctest "${DOCTEST:-}")

export TEST_CASES=${TEST_CASES:-60} PROPERTY_SEED=${PROPERTY_SEED:-20261223}
export GUEST=$work/scene-guest.elf HOST="${HOST_LOADER:+$HOST_LOADER }$work/host-linux-64/out/scene-bake" GDSCRIPT=$root/tools/calls_to_gdscript.py
cmake -S "$root/tests" -B "$build/out" -G Ninja -DCMAKE_CXX_COMPILER="${TOOLCHAIN:-$work/toolchain}/bin/riscv64-linux-gnu-clang++" -DWORK="$work" -DWITNESS="$witness" -DDOCTEST="$doctest" > "$build/configure.log" 2>&1 || { tail -20 "$build/configure.log"; exit 1; }
ninja -C "$build/out" -j"$jobs" > "$build/build.log" 2>&1 || { grep -E "error|undefined|FAILED" "$build/build.log" | head -20; exit 1; }

# A case that the runner did not find would never fail.
written=$(cat "$root"/tests/test_*.cpp | grep -c '^TEST_CASE(')
planted=$(grep -c '^plant(' "$root/tests/plants.cmake")
found=$(ctest --test-dir "$build/out" -N | sed -n 's/^Total Tests: //p')
echo "$written test cases and $planted planted defects, $found found"
[ "$found" = $((written + planted)) ]
ctest --test-dir "$build/out" -j"$jobs" --output-on-failure
