#!/usr/bin/env bash
# style -- shell, Python and Nix files pass their linters, every file names its license, and the pins agree
# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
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

step "Every file names its copyright holder and license" <<'STEP'
reuse lint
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

step -a "Control: a file without a license is refused" <<'STEP'
mkdir "$WORK/copy"
git ls-files -z | xargs -0 cp --parents -t "$WORK/copy"
reuse --root "$WORK/copy" lint --quiet
echo 'int unlicensed;' > "$WORK/copy/guest/unlicensed.h"
if reuse --root "$WORK/copy" lint > "$WORK/copy.log"; then exit 1; fi
grep -q 'guest/unlicensed.h' "$WORK/copy.log"
STEP
