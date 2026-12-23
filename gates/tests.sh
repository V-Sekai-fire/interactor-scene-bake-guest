#!/usr/bin/env bash
# tests -- the doctest and witness-cpp tests of the guest and the Linux host, and the defects that they must catch
# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

step "Every test and planted defect (.#tests)" <<'STEP'
nix build --print-build-logs .#tests -o "$WORK/tests"
nix build .#default.objects -o "$WORK/work"
STEP

step -a "Control: a wrong expected scene is seen" <<'STEP'
cp -r tests "$WORK/changed"
chmod -R u+w "$WORK/changed"
printf x >> "$WORK/changed/gold/small.scn"
for folder in "$PWD/tests" "$WORK/changed"; do
	TESTS=$folder GUEST=$(echo "$WORK"/work*/scene-guest.elf) nix develop --command qemu-riscv64 "$WORK/tests/bin/test_programs" "--test-case=guest: the small scene*" > "$WORK/$(basename "$folder").log" 2>&1 || true
done
grep -q "Status: SUCCESS!" "$WORK/tests.log"
grep -q "Status: FAILURE!" "$WORK/changed.log"
STEP
