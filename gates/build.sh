#!/usr/bin/env bash
# build -- the sealed build of the guest and both hosts, and what their packages hold
# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

cat > "$WORK/holds.sh" <<'HOLDS'
grep -qE '^(Library/)?bin/scene-bake(\.exe)?$' "$1"
grep -qx share/scene-bake/scene-guest.elf "$1"
grep -qx share/scene-bake/licenses/Godot.txt "$1"
HOLDS

step "Build and pack from the pinned sources (.#default)" <<'STEP'
nix build --print-build-logs .#default -o "$WORK/result"
STEP

step "Both packages hold a program, the guest and the licences" <<'STEP'
for system in linux-64 win-64; do
	tar tjf "$WORK"/result/packages/scene-bake-"$(cat VERSION)"-$system.tar.bz2 > "$WORK/list-$system"
	bash -e "$WORK/holds.sh" "$WORK/list-$system"
done
STEP

step -a "Control: a package without the guest is seen" <<'STEP'
printf 'bin/scene-bake\nshare/scene-bake/licenses/Godot.txt\n' > "$WORK/list"
if bash -e "$WORK/holds.sh" "$WORK/list"; then exit 1; fi
STEP
