#!/bin/bash
# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
# Builds the guest and both hosts from the sources in pins.json, tests them and
# packs them. Run it as `nix develop -c bash build.sh`, or as `pixi run build`,
# which needs qemu-riscv64 installed.
set -euo pipefail
root=$(cd "$(dirname "$0")" && pwd)
work=${WORK:-$root/build}
jobs=${JOBS:-6}
mkdir -p "$work"
pin() { python3 -c 'import json, sys; print(json.load(open(sys.argv[1]))[sys.argv[2]][sys.argv[3]])' "$root/pins.json" "$@"; }
fetch() { # name, folder that already holds the source
	if [ -n "$2" ]; then
		[ -d "$work/$1" ] || cp -r --no-preserve=mode "$2" "$work/$1"
		return
	fi
	[ -d "$work/$1/.git" ] || git clone -q --filter=blob:none "https://github.com/$(pin "$1" owner)/$(pin "$1" repo).git" "$work/$1"
	git -C "$work/$1" checkout -q "$(pin "$1" rev)"
}
fetch godot "${GODOT_SOURCE:-}"
fetch libriscv "${LIBRISCV_SOURCE:-}"
# The conda-forge build of Slang has no SPIR-V optimizer, so take the publisher's.
slangc=${SLANGC:-$work/slang/bin/slangc}
if [ ! -x "$slangc" ]; then
	curl -sfL -o "$work/slang.tar.gz" "$(pin slang url)"
	echo "$(pin slang sha256)  $work/slang.tar.gz" | sha256sum -c --quiet
	mkdir -p "$work/slang" && tar xzf "$work/slang.tar.gz" -C "$work/slang"
fi

# What clang needs to compile for RISC-V and for the two systems.
toolchain=${TOOLCHAIN:-$work/toolchain}
[ -n "${TOOLCHAIN:-}" ] || JOBS=$jobs bash "$root/tools/toolchain.sh" "$toolchain"
riscv=$toolchain/bin/riscv64-linux-gnu
# Godot's build calls these two by their bare names, whatever it is told.
mkdir -p "$work/bin"
for tool in ar ranlib; do ln -sf "$(type -p llvm-$tool)" "$work/bin/$tool"; done
export PATH=$work/bin:$PATH

echo "== Godot's core"
cd "$work/godot"
scons -j"$jobs" platform=linuxbsd arch=rv64 target=template_release optimize=size production=no lto=none threads=no use_llvm=yes \
	CC="$riscv-clang" CXX="$riscv-clang++" \
	modules_enabled_by_default=no x11=no wayland=no vulkan=no opengl3=no pulseaudio=no alsa=no speechd=no fontconfig=no udev=no dbus=no \
	sdl=no accesskit=no touch=no use_sowrap=no execinfo=no debug_symbols=no core bin/obj/core > "$work/core.log" 2>&1 || { tail -30 "$work/core.log"; exit 1; }

echo "== The guest"
flags=(-std=gnu++17 -fno-exceptions -march=rv64gc -fPIE -ffp-contract=off -pipe -Os -w -DNDEBUG -DRD_ENABLED -DMOBILE_RD_ENABLED
	-DFORWARD_RD_ENABLED -DLINUXBSD_ENABLED -DUNIX_ENABLED -D_FILE_OFFSET_BITS=64 -DCRASH_HANDLER_ENABLED -D_LIBCPP_REMOVE_TRANSITIVE_INCLUDES
	-DMINIZIP_ENABLED -DBROTLI_ENABLED -DOVERRIDE_ENABLED -DCLIPPER2_ENABLED -DZSTD_STATIC_LINKING_ONLY -Ithirdparty/libpng -Ithirdparty/zstd
	-Ithirdparty/zlib -Ithirdparty/clipper2/include -Ithirdparty/brotli/include -Iplatform/linuxbsd -I.
	-ffunction-sections -fdata-sections -DBASISD_SUPPORT_KTX2=0 "-ffile-prefix-map=$work=." "-ffile-prefix-map=$root=.")
link_flags=(-static "-Wl,--gc-sections" "-Wl,--no-demangle" "-Wl,--error-limit=0" "-Wl,--wrap=malloc" "-Wl,--wrap=realloc")
compile() { "$riscv-clang++" "${flags[@]}" "${@:3}" -c -o "$work/guest/$1.o" "$2"; }
rm -rf "$work/guest" && mkdir -p "$work/guest"
# The tests are made with the same flags.
printf '%s\n' "${flags[@]}" > "$work/guest/compile.flags"
printf '%s\n' "${link_flags[@]}" > "$work/guest/link.flags"
python3 "$root/guest/cut_surface_packer.py" servers/rendering/rendering_server.cpp "$work/guest/surface_packer.cpp"
compile surface_packer "$work/guest/surface_packer.cpp" -Iservers/rendering &
compile os_unix drivers/unix/os_unix.cpp &
compile node scene/main/node.cpp &
compile missing_node scene/main/missing_node.cpp &
compile packed_scene scene/resources/packed_scene.cpp &
compile property_utils scene/property_utils.cpp &
compile guest "$root/guest/guest.cpp" &
for _ in 1 2 3 4 5 6 7; do wait -n; done
"$slangc" "$root/guest/uastc.slang" -target spirv -O3 -o "$work/guest/uastc.spv"
python3 "$root/guest/hdr_table.py" > "$work/guest/hdr_table.slang"
"$slangc" "$root/guest/uastc_hdr.slang" -I "$work/guest" -target spirv -O3 -o "$work/guest/uastc_hdr.spv"
(cd "$work/guest" && "$riscv-clang" -march=rv64gc -c -o uastc.o "$root/guest/uastc.S")
(cd "$root/guest" && "$riscv-clang" -march=rv64gc -c -o "$work/guest/data.o" data.S)
link() { "$riscv-clang++" "${link_flags[@]}" -o "$work/guest/guest.elf" "$work"/guest/*.o bin/obj/core/libcore*.a; }
# The first link lists what the cut left out. The second gives each a stub.
link > "$work/guest/link.log" 2>&1 || true
sed -n "s/^ld.lld: error: undefined symbol: //p" "$work/guest/link.log" | sort -u > "$work/guest/cut.txt"
python3 "$root/guest/stubs.py" "$work/guest/cut.txt" "$work/guest/cut.S"
"$riscv-clang++" -march=rv64gc -c -o "$work/guest/cut.o" "$work/guest/cut.S"
"$riscv-clang++" -march=rv64gc -Os -c -o "$work/guest/cut_called.o" "$root/guest/cut_called.cpp"
link 2>&1 | { grep -E "error|undefined" || true; }
llvm-strip -o "$work/scene-guest.elf" "$work/guest/guest.elf"

echo "== The hosts"
python3 "$root/host/lazy_arena.py" "$work/libriscv/lib/libriscv/memory.cpp"
headers=${VULKAN_HEADERS:-${CONDA_PREFIX:?run this through nix develop or pixi}/include}
rm -rf "$work/headers" && mkdir -p "$work/headers" && cp -r --no-preserve=mode "$headers/vulkan" "$headers/vk_video" "$work/headers/"
configure() { # name, target, CMake system, flags for linking, the folder of translated code
	local dir=$work/host-$1 options; mkdir -p "$dir"
	options="-march=x86-64-v2 -mcrc32 -ffile-prefix-map=$work=. -ffile-prefix-map=$root=. -ffile-prefix-map=$(realpath "$toolchain")=."
	cmake -S "$root/host" -B "$dir/out" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_SYSTEM_NAME="$3" -DCMAKE_SYSTEM_PROCESSOR=x86_64 \
		-DCMAKE_C_COMPILER="$toolchain/bin/$2-clang" -DCMAKE_CXX_COMPILER="$toolchain/bin/$2-clang++" \
		-DCMAKE_AR="$(type -p llvm-ar)" -DCMAKE_RANLIB="$(type -p llvm-ranlib)" \
		-DCMAKE_C_FLAGS="$options" -DCMAKE_CXX_FLAGS="$options" -DCMAKE_EXE_LINKER_FLAGS="-s -Wl,--gc-sections $4" \
		-DLIBRISCV="$work/libriscv" -DVULKAN_HEADERS="$work/headers" -DTRANSLATED="${5:-}" > "$dir/configure.log" 2>&1 || { tail -20 "$dir/configure.log"; exit 1; }
}
make() { ninja -C "$work/host-$1/out" -j"$jobs" "$2" > "$work/host-$1/build.log" 2>&1 || { tail -30 "$work/host-$1/build.log"; exit 1; }; }
# The guest becomes C, which each host is built with, so that nothing is interpreted.
linux=(linux-64 x86_64-linux-gnu Linux "-Wl,--as-needed")
configure "${linux[@]}"
make linux-64 scene-translate
rm -rf "$work/translated" && mkdir -p "$work/translated"
${HOST_LOADER:-} "$work/host-linux-64/out/scene-translate" "$work/scene-guest.elf" "$work/translated" 64
configure "${linux[@]}" "$work/translated"
make linux-64 scene-bake
# The linker would ask Windows for a stack of only 1 MB.
configure win-64 x86_64-windows-gnu Windows -Wl,--stack,16777216 "$work/translated"
make win-64 scene-bake

echo "== Test and pack"
[ -n "${SKIP_TESTS:-}" ] || bash "$root/tests/run.sh" "$work"
python3 "$root/tools/package.py" "$work"
