# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
{
  description = "Builds Godot 4.8 scenes with Basis Universal textures from a RISC-V guest";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/e713fda5ec9fad59317d86214b1ee646a11896ea";

  outputs =
    { self, nixpkgs }:
    let
      system = "x86_64-linux";
      pkgs = nixpkgs.legacyPackages.${system};
      inherit (pkgs) lib;
      pins = lib.importJSON ./pins.json;
      cross = pkgs.pkgsCross.riscv64;

      # build.sh calls the cross tools by their Debian names. The guest is static, so they also see the static C library.
      crossTools = pkgs.runCommand "riscv64-linux-gnu-tools" { } ''
        mkdir -p $out/bin
        for tool in gcc g++; do
          cat > $out/bin/riscv64-linux-gnu-$tool <<TOOL
        #!${pkgs.runtimeShell}
        export NIX_HARDENING_ENABLE=
        exec ${cross.stdenv.cc}/bin/${cross.stdenv.cc.targetPrefix}$tool -L${cross.glibc.static}/lib "\$@"
        TOOL
          chmod +x $out/bin/riscv64-linux-gnu-$tool
        done
        for tool in ar ranlib strip; do
          ln -s ${cross.stdenv.cc.bintools}/bin/${cross.stdenv.cc.targetPrefix}$tool $out/bin/riscv64-linux-gnu-$tool
        done
        # The builds call these three by their bare names.
        ln -s riscv64-linux-gnu-ar $out/bin/ar
        ln -s riscv64-linux-gnu-ranlib $out/bin/ranlib
        ln -s ${cross.stdenv.cc.bintools}/bin/${cross.stdenv.cc.targetPrefix}c++filt $out/bin/c++filt
      '';

      # The publisher's build, as in build.sh, so every build compiles the texture encoder with the same compiler.
      slang = pkgs.stdenv.mkDerivation {
        pname = "slang";
        inherit (pins.slang) version;
        src = pkgs.fetchurl { inherit (pins.slang) url sha256; };
        sourceRoot = ".";
        nativeBuildInputs = [ pkgs.autoPatchelfHook ];
        buildInputs = [ pkgs.stdenv.cc.cc.lib ];
        autoPatchelfIgnoreMissingDeps = true;
        # It opens its optimizer by name while running.
        appendRunpaths = [ "${placeholder "out"}/lib" ];
        installPhase = "mkdir $out && cp -r bin lib $out/";
      };

      # What tools/toolchain.sh writes, apart from the build, so that a changed program does not repeat it.
      llvm = pkgs.llvmPackages_23;
      python = pkgs.python3.withPackages (python: [ python.zstandard ]);
      toolchain = pkgs.stdenvNoCC.mkDerivation {
        name = "scene-bake-toolchain";
        src = lib.fileset.toSource {
          root = ./.;
          fileset = lib.fileset.unions [
            ./pins.json
            ./tools/toolchain.sh
          ];
        };
        nativeBuildInputs = compiler ++ [
          pkgs.cmake
          pkgs.ninja
          python
        ];
        DOWNLOADS = pkgs.linkFarm "scene-bake-downloads" (
          lib.mapAttrs (_: pin: pkgs.fetchurl { inherit (pin) url sha256; }) (
            lib.filterAttrs (name: pin: pin ? url && name != "slang") pins
          )
        );
        dontConfigure = true;
        dontFixup = true;
        buildPhase = "JOBS=$NIX_BUILD_CORES bash tools/toolchain.sh $out";
        dontInstall = true;
      };
      # Without the Nix wrapper, which would add this computer's libraries.
      compiler = [
        llvm.clang-unwrapped
        llvm.lld
        llvm.llvm
      ];

      tools = compiler ++ [
        crossTools
        slang
        python
        pkgs.cmake
        pkgs.curl
        pkgs.git
        pkgs.ninja
        pkgs.pkg-config
        pkgs.qemu-user
        pkgs.scons
      ];
      environment = {
        SLANGC = "${slang}/bin/slangc";
        TOOLCHAIN = toolchain;
        WITNESS = source "witness";
        DOCTEST = source "doctest";
        VULKAN_HEADERS = "${pkgs.vulkan-headers}/include";
      };
      source =
        name:
        pkgs.fetchFromGitHub {
          inherit (pins.${name}) owner repo rev;
          hash = pins.${name}.narHash;
        };

      loader = "${pkgs.glibc}/lib/ld-linux-x86-64.so.2";

      sceneBake = pkgs.stdenvNoCC.mkDerivation (
        environment
        // {
          pname = "scene-bake";
          version = lib.trim (builtins.readFile ./VERSION);
          outputs = [
            "out"
            "objects"
          ];
          src = lib.fileset.toSource {
            root = ./.;
            fileset = lib.fileset.unions [
              ./LICENSE
              ./VERSION
              ./build.sh
              ./guest
              ./host
              ./notices
              ./pins.json
              ./tools
            ];
          };
          nativeBuildInputs = tools;
          GODOT_SOURCE = source "godot";
          LIBRISCV_SOURCE = source "libriscv";
          # The hosts are for any Linux, so they name a loader that the sandbox does not have.
          HOST_LOADER = loader;
          dontConfigure = true;
          dontFixup = true;
          buildPhase = ''
            export HOME=$TMPDIR/home WORK=$TMPDIR/work JOBS=$NIX_BUILD_CORES
            mkdir -p $HOME
            SKIP_TESTS=1 bash build.sh
          '';
          installPhase = ''
            install -Dm755 $WORK/host-linux-64/out/scene-bake $out/bin/scene-bake
            install -Dm644 $WORK/scene-guest.elf $out/share/scene-bake/scene-guest.elf
            cp -r $WORK/packages $out/packages

            # What the tests need of the work folder.
            mkdir -p $objects
            cd $WORK
            find godot guest \( -name '*.h' -o -name '*.hpp' -o -name '*.inc' -o -name '*.flags' -o -name 'libcore*.a' -o -path 'guest/*.o' \) \
              -print0 | xargs -0 cp --parents -t $objects
            install -Dm755 scene-guest.elf $objects/scene-guest.elf
            install -Dm755 host-linux-64/out/scene-bake $objects/host-linux-64/out/scene-bake
          '';
        }
      );

      # Apart from the build, so that a changed test does not repeat it.
      tests = pkgs.stdenvNoCC.mkDerivation {
        pname = "scene-bake-tests";
        inherit (sceneBake) version;
        src = lib.fileset.toSource {
          root = ./.;
          fileset = lib.fileset.unions [
            ./guest
            ./pins.json
            ./tests
            ./tools/calls_to_gdscript.py
          ];
        };
        nativeBuildInputs = tools;
        inherit (environment) WITNESS DOCTEST;
        HOST_LOADER = loader;
        dontConfigure = true;
        dontFixup = true;
        buildPhase = ''
          TESTS_BUILD=$TMPDIR/tests JOBS=$NIX_BUILD_CORES bash tests/run.sh ${sceneBake.objects}
        '';
        installPhase = "install -Dm755 $TMPDIR/tests/out/test_programs $out/bin/test_programs";
      };

      # The host with its guest, on any Linux with Nix.
      run = pkgs.writeShellApplication {
        name = "scene-bake";
        text = ''
          exec ${loader} --library-path "${pkgs.vulkan-loader}/lib:${pkgs.glibc}/lib''${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
            ${sceneBake}/bin/scene-bake "$@" ${sceneBake}/share/scene-bake/scene-guest.elf
        '';
      };
      gdscript = pkgs.writeShellApplication {
        name = "calls-to-gdscript";
        text = "exec ${pkgs.python3}/bin/python3 ${./tools/calls_to_gdscript.py}";
      };

      gates = pkgs.writeShellApplication {
        name = "gates";
        runtimeInputs = [
          pkgs.coreutils
          pkgs.curl
          pkgs.git
          pkgs.gnugrep
          pkgs.procps
          pkgs.python3
        ];
        text = ''exec python3 "$(git rev-parse --show-toplevel)/gates/run.py" "$@"'';
      };
    in
    {
      packages.${system} = {
        default = sceneBake;
        inherit tests toolchain;
      };

      # The tools of the build and the gates: `bash build.sh` works inside it.
      devShells.${system}.default = pkgs.mkShellNoCC (
        environment
        // {
          GODOT = source "godot";
          LIBRISCV = source "libriscv";
          # Without the Nix wrapper, whose include folders are those of this computer and not of the guest.
          CLANG_TIDY = "${llvm.clang-unwrapped}/bin/clang-tidy";
          CLANG = "${llvm.clang}/bin/clang++";
          packages = tools ++ [
            pkgs.nixfmt
            pkgs.reuse
            pkgs.ruff
            pkgs.shellcheck
            llvm.clang-tools
          ];
        }
      );

      apps.${system} = {
        default = {
          type = "app";
          program = lib.getExe run;
          meta.description = "Turn a call list into a Godot scene, or a scene into a call list";
        };
        gdscript = {
          type = "app";
          program = lib.getExe gdscript;
          meta.description = "Write a call list as GDScript";
        };
        gates = {
          type = "app";
          program = lib.getExe gates;
          meta.description = "Run this repository's gates and print a table of the results";
        };
      };

      formatter.${system} = pkgs.nixfmt;
    };
}
