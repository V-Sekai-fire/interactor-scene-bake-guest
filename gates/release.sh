#!/usr/bin/env bash
# release -- the published packages are the ones pinned here and still write the test scene (reads the network)
# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

step -t 300 "Download both packages of the release and compare their SHA-256" <<'STEP'
while read -r _ file; do
	name=${file%.tar.bz2} version=${file#scene-bake-}
	version=${version%-*-64.tar.bz2}
	oras pull --no-tty --output "$WORK" "ghcr.io/v-sekai-fire/interactor-scene-bake-guest/${name#"scene-bake-$version-"}/scene-bake:$version-0"
done < tests/release.sha256
cd "$WORK"
sha256sum -c "$ROOT/tests/release.sha256"
STEP

step "Build the tests (.#tests)" <<'STEP'
nix build .#tests -o "$WORK/tests"
STEP

step -t 300 "Each published guest writes the test scene" <<'STEP'
for package in "$WORK"/*.tar.bz2; do
	mkdir "$WORK/unpacked"
	tar xjf "$package" -C "$WORK/unpacked" share/scene-bake/scene-guest.elf
	chmod +x "$WORK/unpacked/share/scene-bake/scene-guest.elf"
	TESTS=$PWD/tests GUEST=$WORK/unpacked/share/scene-bake/scene-guest.elf nix develop --command qemu-riscv64 "$WORK/tests/bin/test_programs" "--test-case=guest: the small scene*"
	rm -r "$WORK/unpacked"
done
STEP

step -a "Control: a changed package is refused" <<'STEP'
cd "$WORK"
for package in *.tar.bz2; do printf x >> "$package"; done
if sha256sum -c "$ROOT/tests/release.sha256" > control.log 2>&1; then exit 1; fi
grep -q FAILED control.log
STEP
