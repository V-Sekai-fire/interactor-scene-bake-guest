#!/usr/bin/env bash
# build -- the sealed build of the guest and both hosts, whose test scene must match byte for byte
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

step "Build, test and pack from the pinned sources (.#default)" <<'STEP'
nix build --print-build-logs .#default -o "$WORK/result"
STEP

step "Both packages hold a program, the guest and the licences" <<'STEP'
for system in linux-64 win-64; do
	tar tjf "$WORK"/result/packages/scene-bake-"$(cat VERSION)"-$system.tar.bz2 > "$WORK/list"
	grep -qE '^(Library/)?bin/scene-bake(\.exe)?$' "$WORK/list"
	grep -qx share/scene-bake/scene-guest.elf "$WORK/list"
	grep -qx share/scene-bake/licenses/Godot.txt "$WORK/list"
done
STEP

step "The test again, outside the seal" <<'STEP'
nix develop --command python3 tests/check.py --guest "$WORK/result/share/scene-bake/scene-guest.elf" --host "$WORK/result/bin/scene-bake"
STEP

step -a "Control: a wrong expected scene is seen" <<'STEP'
cp -r tests "$WORK/tests"
chmod -R u+w "$WORK/tests"
tr '0-9a-f' '1-9a-f0' < tests/small.sha256 > "$WORK/tests/small.sha256"
if nix develop --command python3 "$WORK/tests/check.py" --guest "$WORK/result/share/scene-bake/scene-guest.elf" > "$WORK/control.log" 2>&1; then exit 1; fi
grep -q "the guest gave" "$WORK/control.log"
STEP
