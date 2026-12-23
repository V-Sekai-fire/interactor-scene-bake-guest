#!/usr/bin/env bash
# style -- shell, Python, Nix, C++ and Slang files pass their linters, every file names its license, and the pins agree
# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

export GATE_SHELL="."

step "shellcheck" <<'STEP'
shellcheck -x -e SC1091 build.sh gates/*.sh tests/*.sh tools/*.sh
STEP

step "ruff" <<'STEP'
ruff check --no-cache --select E9,F .
STEP

step "nixfmt" <<'STEP'
nixfmt --check flake.nix
STEP

# Slang has no linter of its own: its compiler's warnings, all of them and as errors, are the check.
cat > "$WORK/slang-lint" <<'LINT'
#!/usr/bin/env bash
exec "$SLANGC" "$@" -target spirv -O3 -Wall -Wextra -Wpedantic -warnings-as-errors all -restrictive-capability-check -validate-with-downstream-compiler
LINT
chmod +x "$WORK/slang-lint"

step "slangc with every warning an error" <<'STEP'
python3 guest/hdr_table.py > "$WORK/hdr_table.slang"
for shader in uastc uastc_hdr; do
	"$WORK/slang-lint" "guest/$shader.slang" -I "$WORK" -o "$WORK/$shader.spv"
	test -s "$WORK/$shader.spv"
done
STEP

step "clang-format on the C++ and the shaders" <<'STEP'
git ls-files -z "*.h" "*.hpp" "*.cpp" "*.slang" | xargs -0 clang-format --style=file:.clang-format --dry-run --Werror
STEP

step "Godot's own settings, header guards and file format" <<'STEP'
cmp .clang-format "$GODOT/.clang-format"
cmp .clang-tidy "$GODOT/.clang-tidy"
# These two scripts repair files, so they get a copy, and must find nothing to repair.
mkdir "$WORK/cpp"
git ls-files -z "*.h" "*.hpp" "*.cpp" "*.slang" | xargs -0 cp --parents -t "$WORK/cpp"
cd "$WORK/cpp"
find . -name "*.h*" -print0 | xargs -0 python3 "$GODOT/misc/scripts/header_guards.py" > "$WORK/repaired"
find . -type f -print0 | xargs -0 python3 "$GODOT/misc/scripts/file_format.py" >> "$WORK/repaired"
cat "$WORK/repaired"
test ! -s "$WORK/repaired"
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

step -a "Control: a shader with a wrong indent is refused" <<'STEP'
sed 's/^\treturn/\t return/' guest/uastc.slang > "$WORK/indent.slang"
if clang-format --style=file:.clang-format --dry-run --Werror "$WORK/indent.slang" 2> "$WORK/format.log"; then exit 1; fi
grep -q clang-format-violations "$WORK/format.log"
STEP

step -a "Control: a shader with a block without braces is refused" <<'STEP'
printf 'void f() {\n\tif (true) {\n\t\treturn;\n\t}\n}\n' > "$WORK/braces.slang"
clang-format --style=file:.clang-format --dry-run --Werror "$WORK/braces.slang"
printf 'void f() {\n\tif (true)\n\t\treturn;\n}\n' > "$WORK/braces.slang"
if clang-format --style=file:.clang-format --dry-run --Werror "$WORK/braces.slang" 2> "$WORK/braces.log"; then exit 1; fi
grep -q clang-format-violations "$WORK/braces.log"
STEP

step -a "Control: a shader that reads an unset variable is refused" <<'STEP'
printf 'RWStructuredBuffer<uint> o;\n[shader("compute")][numthreads(1, 1, 1)] void main() { uint x%s; o[0] = x; }\n' ' = 1' > "$WORK/good.slang"
"$WORK/slang-lint" "$WORK/good.slang" -o "$WORK/good.spv"
sed 's/ = 1;/;/' "$WORK/good.slang" > "$WORK/bad.slang"
if "$WORK/slang-lint" "$WORK/bad.slang" -o "$WORK/bad.spv" > "$WORK/slang.log" 2>&1; then exit 1; fi
grep -q E41016 "$WORK/slang.log"
STEP

step -a "Control: a file without a license is refused" <<'STEP'
mkdir "$WORK/copy"
git ls-files -z | xargs -0 cp --parents -t "$WORK/copy"
reuse --root "$WORK/copy" lint --quiet
echo 'int unlicensed;' > "$WORK/copy/guest/unlicensed.h"
if reuse --root "$WORK/copy" lint > "$WORK/copy.log"; then exit 1; fi
grep -q 'guest/unlicensed.h' "$WORK/copy.log"
STEP
