#!/bin/bash
# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
# Gives clang-23 what it needs to compile for another system: a C library, and LLVM's own C++ library, unwinder and
# builtins. toolchain.sh <folder> writes <folder>/bin/<target>-clang and -clang++. The downloads are those in
# pins.json; a folder in DOWNLOADS may already hold them.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
out=$(realpath -m "$1")
jobs=${JOBS:-6}
work=$out/work
downloads=${DOWNLOADS:-$work/downloads}
! cmp -s "$root/pins.json" "$out/pins.json" || exit 0
rm -rf "$out" && mkdir -p "$out/bin" "$work"
pin() { python3 -c 'import json, sys; print(json.load(open(sys.argv[1]))[sys.argv[2]][sys.argv[3]])' "$root/pins.json" "$@"; }
download() { # name in pins.json: prints the path of the file
	local file=$downloads/$1
	if [ ! -e "$file" ]; then
		mkdir -p "$downloads"
		curl -sfL --retry 3 -o "$file" "$(pin "$1" url)"
	fi
	echo "$(pin "$1" sha256)  $file" | sha256sum -c --quiet >&2
	echo "$file"
}
conda() { # name in pins.json, folder: unpacks a conda package
	mkdir -p "$2"
	python3 -c '
import sys, tarfile, zipfile, zstandard
package = zipfile.ZipFile(sys.argv[1])
[name] = [n for n in package.namelist() if n.startswith("pkg-")]
with zstandard.ZstdDecompressor().stream_reader(package.open(name)) as data:
    tarfile.open(fileobj=data, mode="r|").extractall(sys.argv[2], filter="tar")' "$(download "$1")" "$2"
}
compiler() { # target, folder of its builtins, flags for linking: writes the commands
	# clang looks for its own headers and for the builtins in one folder.
	mkdir -p "$out/$1/resource/lib"
	cp -rL --no-preserve=mode "$(clang-23 -print-resource-dir)/include" "$out/$1/resource/include"
	[ -z "$2" ] || cp -r --no-preserve=mode "$2" "$out/$1/resource/lib/"
	local tool mode
	for tool in clang clang++; do
		[ $tool = clang ] && mode=gcc || mode=g++
		cat > "$out/bin/$1-$tool" <<-COMMAND
			#!/bin/sh
			here=\$(dirname "\$(dirname "\$(readlink -f "\$0")")")/$1
			exec clang-23 --driver-mode=$mode --target=$1 --sysroot="\$here" -resource-dir="\$here/resource" \\
				--start-no-unused-arguments -fuse-ld=lld -rtlib=compiler-rt -stdlib=libc++ -unwindlib=libunwind $3 --end-no-unused-arguments "\$@"
		COMMAND
		chmod +x "$out/bin/$1-$tool"
	done
}

linux() { # target, name of its C library in pins.json, flags for linking, flags for LLVM's libraries
	local target=$1 build=$work/$1
	echo "== LLVM's libraries for $target"
	conda "$2" "$build/glibc"
	conda "$2-headers" "$build/glibc"
	mkdir -p "$out/$target"
	cp -a "$build"/glibc/*/sysroot/. "$out/$target/"
	chmod -R u+w "$out/$target"
	compiler "$target" "" "$3"
	local flags="-ffile-prefix-map=$out=. -ffunction-sections -fdata-sections $4" command=$out/bin/$target-clang
	# The compiler has nothing to link a program with until these libraries are there.
	cmake -S "$work/llvm/runtimes" -B "$build/out" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY \
		-DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR="${target%%-*}" -DCMAKE_{C,CXX,ASM}_COMPILER_TARGET="$target" \
		-DCMAKE_C_COMPILER="$command" -DCMAKE_ASM_COMPILER="$command" -DCMAKE_CXX_COMPILER="$command++" \
		-DCMAKE_AR="$(type -p llvm-ar)" -DCMAKE_RANLIB="$(type -p llvm-ranlib)" -DCMAKE_{C,CXX,ASM}_FLAGS="$flags" \
		-DCMAKE_INSTALL_PREFIX="$out/$target/usr" -DLLVM_ENABLE_RUNTIMES="compiler-rt;libunwind;libcxxabi;libcxx" -DLLVM_INCLUDE_TESTS=OFF \
		-DCOMPILER_RT_INSTALL_PATH="$out/$target/resource" -DCOMPILER_RT_DEFAULT_TARGET_ONLY=ON \
		-DCOMPILER_RT_BUILD_{SANITIZERS,XRAY,LIBFUZZER,PROFILE,CTX_PROFILE,MEMPROF,ORC,GWP_ASAN}=OFF \
		-DLIB{UNWIND,CXXABI,CXX}_ENABLE_SHARED=OFF -DLIB{UNWIND,CXXABI,CXX}_INCLUDE_TESTS=OFF -DLIB{UNWIND,CXXABI,CXX}_USE_COMPILER_RT=ON \
		-DLIBCXXABI_USE_LLVM_UNWINDER=ON -DLIBCXX_CXX_ABI=libcxxabi -DLIBCXX_ENABLE_STATIC_ABI_LIBRARY=ON \
		-DLIBCXX_INCLUDE_BENCHMARKS=OFF -DLIBCXX_INSTALL_MODULES=OFF \
		> "$build/configure.log" 2>&1 || { tail -30 "$build/configure.log" >&2; exit 1; }
	ninja -C "$build/out" -j"$jobs" install > "$build/build.log" 2>&1 || { grep -E "error|FAILED" "$build/build.log" | head -30 >&2; exit 1; }
}
windows() { # target
	echo "== The libraries for $1"
	mkdir -p "$out/$1" "$work/mingw"
	tar xJf "$(download llvm-mingw)" -C "$work/mingw" --strip-components=1 --wildcards --exclude='*/bin/*' \
		'*/x86_64-w64-mingw32/*' '*/generic-w64-mingw32/*' '*/include/*' '*/windows/libclang_rt.builtins-x86_64.a'
	cp -rL "$work/mingw/x86_64-w64-mingw32/"{include,lib} "$out/$1/"
	# Its libraries also come as DLLs, which -static passes over. The linker would write the time into the program.
	compiler "$1" "$work"/mingw/lib/clang/*/lib/windows "-static -Wl,--no-insert-timestamp"
}

mkdir -p "$work/llvm"
source=llvm-project-$(pin llvm version).src
tar xJf "$(download llvm)" -C "$work/llvm" --strip-components=1 "$source"/{cmake,runtimes,compiler-rt,libunwind,libcxxabi,libcxx,libc,llvm/cmake,llvm/utils}
# Some builds of clang, such as that of nixpkgs, name no loader on their own.
linux x86_64-linux-gnu glibc-linux-64 -Wl,--dynamic-linker=/lib64/ld-linux-x86-64.so.2 ""
linux riscv64-linux-gnu glibc-linux-riscv64 -static -march=rv64gc
windows x86_64-windows-gnu
rm -rf "$work"
cp "$root/pins.json" "$out/"
