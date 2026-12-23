#!/bin/bash
# Builds the guest and both hosts from pinned sources, tests them and packs
# them. Needs the riscv64-linux-gnu GCC 13 cross compiler and qemu-riscv64.
# Everything else comes from pixi. Run it as: pixi run build
set -euo pipefail
root=$(cd "$(dirname "$0")" && pwd)
work=${WORK:-$root/build}
godot=6b1d992 godot_url=https://github.com/V-Sekai-fire/godot-4-8-stable.git
libriscv=4e3f80f libriscv_url=https://github.com/libriscv/libriscv.git
jobs=${JOBS:-6}
mkdir -p "$work"
fetch() { # folder, address, commit
	[ -d "$work/$1/.git" ] || git clone -q --filter=blob:none "$2" "$work/$1"
	git -C "$work/$1" checkout -q "$3"
}
fetch godot $godot_url $godot
fetch libriscv $libriscv_url $libriscv
# The conda-forge build of Slang has no SPIR-V optimizer, so take the publisher's.
slang=2026.24.2 slang_sha256=3f44ec49175057f46ec4391d632c0ee32088e44c84b621694f744684cf39bafc
if [ ! -x "$work/slang/bin/slangc" ]; then
	curl -sfL -o "$work/slang.tar.gz" "https://github.com/shader-slang/slang/releases/download/v$slang/slang-$slang-linux-x86_64.tar.gz"
	echo "$slang_sha256  $work/slang.tar.gz" | sha256sum -c --quiet
	mkdir -p "$work/slang" && tar xzf "$work/slang.tar.gz" -C "$work/slang"
fi

echo "== Godot's core"
cd "$work/godot"
scons -j"$jobs" platform=linuxbsd arch=rv64 target=template_release optimize=size production=no lto=none threads=no use_llvm=no \
	CC=riscv64-linux-gnu-gcc CXX=riscv64-linux-gnu-g++ AR=riscv64-linux-gnu-ar RANLIB=riscv64-linux-gnu-ranlib \
	modules_enabled_by_default=no x11=no wayland=no vulkan=no opengl3=no pulseaudio=no alsa=no speechd=no fontconfig=no udev=no dbus=no \
	sdl=no accesskit=no touch=no use_sowrap=no execinfo=no debug_symbols=no core bin/obj/core > "$work/core.log" 2>&1 || { tail -30 "$work/core.log"; exit 1; }

echo "== The guest"
flags="-std=gnu++17 -fno-exceptions -march=rv64gc -fPIE -ffp-contract=off -pipe -Os -w -DNDEBUG -DRD_ENABLED -DMOBILE_RD_ENABLED
	-DFORWARD_RD_ENABLED -DLINUXBSD_ENABLED -DUNIX_ENABLED -D_FILE_OFFSET_BITS=64 -DCRASH_HANDLER_ENABLED -D_LIBCPP_REMOVE_TRANSITIVE_INCLUDES
	-DMINIZIP_ENABLED -DBROTLI_ENABLED -DOVERRIDE_ENABLED -DCLIPPER2_ENABLED -DZSTD_STATIC_LINKING_ONLY -Ithirdparty/libpng -Ithirdparty/zstd
	-Ithirdparty/zlib -Ithirdparty/clipper2/include -Ithirdparty/brotli/include -Iplatform/linuxbsd -I.
	-ffunction-sections -fdata-sections -DBASISD_SUPPORT_KTX2=0 -ffile-prefix-map=$work=. -ffile-prefix-map=$root=."
compile() { riscv64-linux-gnu-g++ $flags "${@:3}" -c -o "$work/guest/$1.o" "$2"; }
rm -rf "$work/guest" && mkdir -p "$work/guest"
python3 "$root/guest/cut_surface_packer.py" servers/rendering/rendering_server.cpp "$work/guest/surface_packer.cpp"
compile surface_packer "$work/guest/surface_packer.cpp" -Iservers/rendering &
compile os_unix drivers/unix/os_unix.cpp &
compile node scene/main/node.cpp &
compile missing_node scene/main/missing_node.cpp &
compile packed_scene scene/resources/packed_scene.cpp &
compile property_utils scene/property_utils.cpp &
compile guest "$root/guest/guest.cpp" &
for _ in 1 2 3 4 5 6 7; do wait -n; done
"$work/slang/bin/slangc" "$root/guest/uastc.slang" -target spirv -O3 -o "$work/guest/uastc.spv"
(cd "$work/guest" && riscv64-linux-gnu-gcc -march=rv64gc -c -o uastc.o "$root/guest/uastc.S")
link() { riscv64-linux-gnu-g++ -static -Wl,--gc-sections -Wl,--no-demangle -o "$work/guest/guest.elf" "$work"/guest/*.o bin/obj/core/libcore*.a; }
# The first link lists what the cut left out. The second gives each a stub.
link > "$work/guest/link.log" 2>&1 || true
grep -oE "undefined reference to .*" "$work/guest/link.log" | sed "s/undefined reference to //" | tr -d "\`'" | sort -u > "$work/guest/cut.txt"
python3 "$root/guest/stubs.py" "$work/guest/cut.txt" "$work/guest/cut.S"
riscv64-linux-gnu-g++ -march=rv64gc -c -o "$work/guest/cut.o" "$work/guest/cut.S"
riscv64-linux-gnu-g++ -march=rv64gc -Os -c -o "$work/guest/cut_called.o" "$root/guest/cut_called.cpp"
link 2>&1 | { grep -E "error|undefined" || true; }
riscv64-linux-gnu-strip -o "$work/scene-guest.elf" "$work/guest/guest.elf"

echo "== The hosts"
headers=$(dirname "$(dirname "$(find -L "${CONDA_PREFIX:?run this through pixi}" -name vulkan.h | head -1)")")
rm -rf "$work/headers" && mkdir -p "$work/headers" && cp -r "$headers/vulkan" "$headers/vk_video" "$work/headers/"
host() { # name, zig target, CMake system
	local dir=$work/host-$1; mkdir -p "$dir"
	for tool in cc c++; do printf '#!/bin/sh\nexec zig %s -target %s -mcpu=x86_64_v2+crc32 "$@"\n' $tool "$2" > "$dir/$tool"; done
	for tool in ar ranlib; do printf '#!/bin/sh\nexec zig %s "$@"\n' $tool > "$dir/$tool"; done
	chmod +x "$dir"/{cc,c++,ar,ranlib}
	cmake -S "$root/host" -B "$dir/out" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_SYSTEM_NAME="$3" -DCMAKE_SYSTEM_PROCESSOR=x86_64 \
		-DCMAKE_C_COMPILER="$dir/cc" -DCMAKE_CXX_COMPILER="$dir/c++" -DCMAKE_AR="$dir/ar" -DCMAKE_RANLIB="$dir/ranlib" \
		-DCMAKE_CXX_FLAGS="-ffile-prefix-map=$work=. -ffile-prefix-map=$root=." -DCMAKE_EXE_LINKER_FLAGS=-s \
		-DLIBRISCV="$work/libriscv" -DVULKAN_HEADERS="$work/headers" > "$dir/configure.log" 2>&1 || { tail -20 "$dir/configure.log"; exit 1; }
	ninja -C "$dir/out" -j"$jobs" scene-bake > "$dir/build.log" 2>&1 || { tail -30 "$dir/build.log"; exit 1; }
}
host linux-64 x86_64-linux-gnu.2.28 Linux
host win-64 x86_64-windows-gnu Windows

echo "== Test and pack"
python3 "$root/tests/check.py" "$work"
python3 "$root/tools/package.py" "$work"
