#!/usr/bin/env bash
# tidy -- the C++ passes Godot's own clang-tidy checks
# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

export GATE_SHELL="."

step -t 7200 "Build the guest, whose headers and flags the checks read" <<'STEP'
nix build '.#default^objects' -o "$WORK/built"
STEP

step "Write how each file is compiled" <<'STEP'
mkdir "$WORK/empty"
echo > "$WORK/empty/part.c"
cmake -S host -B "$WORK/host" -G Ninja -DCMAKE_C_COMPILER="$TOOLCHAIN/bin/x86_64-linux-gnu-clang" -DCMAKE_CXX_COMPILER="$TOOLCHAIN/bin/x86_64-linux-gnu-clang++" \
	-DLIBRISCV="$LIBRISCV" -DVULKAN_HEADERS="$VULKAN_HEADERS" -DTRANSLATED="$WORK/empty"
python3 gates/compile_commands.py "$WORK/built-objects" "$WORK"
STEP

cat > "$WORK/tidy" <<'TIDY'
#!/usr/bin/env bash
exec "$CLANG_TIDY" -p "$WORK" --quiet --warnings-as-errors='*' --header-filter="^$ROOT/(guest|host|tests)/" "$@"
TIDY
chmod +x "$WORK/tidy"

# TIDY_FIX=1 repairs what it can instead, one file after the other, since they share headers.
step "clang-tidy" <<'STEP'
if [ -n "${TIDY_FIX:-}" ]; then
	for file in {guest,host,tests}/*.cpp; do "$WORK/tidy" --fix "$file" || true; done
fi
printf '%s\n' {guest,host,tests}/*.cpp | xargs -P 4 -n 1 "$WORK/tidy"
STEP

step -a "Control: a parameter without its prefix is refused" <<'STEP'
printf 'int f(int p_a) {\n\treturn p_a;\n}\n' > "$WORK/named.cpp"
cp .clang-tidy .clang-format "$WORK/"
"$CLANG_TIDY" --quiet --warnings-as-errors='*' "$WORK/named.cpp" --
sed -i 's/p_a/a/g' "$WORK/named.cpp"
if "$CLANG_TIDY" --quiet --warnings-as-errors='*' "$WORK/named.cpp" -- > "$WORK/tidy.log" 2>&1; then exit 1; fi
grep -q readability-identifier-naming "$WORK/tidy.log"
STEP
