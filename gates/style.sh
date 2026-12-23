#!/usr/bin/env bash
# style -- shell, Python and Nix files pass their linters, and the pins agree
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

export GATE_SHELL="."

step "shellcheck" <<'STEP'
shellcheck -x -e SC1091 build.sh gates/*.sh tests/*.sh
STEP

step "ruff" <<'STEP'
ruff check --no-cache --select E9,F .
STEP

step "nixfmt" <<'STEP'
nixfmt --check flake.nix
STEP

step "VERSION and pixi.toml agree" <<'STEP'
grep -qx "version = \"$(cat VERSION)\"" pixi.toml
STEP

step -a "Control: a script with an unquoted variable is refused" <<'STEP'
# shellcheck disable=SC2016
printf '#!/bin/bash\nrm $1\n' > "$WORK/bad.sh"
if shellcheck "$WORK/bad.sh" > "$WORK/bad.log"; then exit 1; fi
grep -q SC2086 "$WORK/bad.log"
STEP
