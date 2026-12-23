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

      tools = [
        crossTools
        slang
        (pkgs.python3.withPackages (python: [ python.zstandard ]))
        pkgs.cmake
        pkgs.curl
        pkgs.git
        pkgs.ninja
        pkgs.pkg-config
        pkgs.qemu-user
        pkgs.scons
        pkgs.zig_0_17
      ];
      environment = {
        SLANGC = "${slang}/bin/slangc";
        VULKAN_HEADERS = "${pkgs.vulkan-headers}/include";
      };
      source =
        name:
        pkgs.fetchFromGitHub {
          inherit (pins.${name}) owner repo rev;
          hash = pins.${name}.narHash;
        };

      sceneBake = pkgs.stdenvNoCC.mkDerivation (
        environment
        // {
          pname = "scene-bake";
          version = lib.trim (builtins.readFile ./VERSION);
          src = lib.fileset.toSource {
            root = ./.;
            fileset = lib.fileset.unions [
              ./LICENSE
              ./VERSION
              ./build.sh
              ./guest
              ./host
              ./licenses
              ./pins.json
              ./tests
              ./tools
            ];
          };
          nativeBuildInputs = tools;
          GODOT_SOURCE = source "godot";
          LIBRISCV_SOURCE = source "libriscv";
          dontConfigure = true;
          dontFixup = true;
          buildPhase = ''
            export HOME=$TMPDIR/home ZIG_GLOBAL_CACHE_DIR=$TMPDIR/zig WORK=$TMPDIR/work JOBS=$NIX_BUILD_CORES
            mkdir -p $HOME
            bash build.sh
          '';
          installPhase = ''
            install -Dm755 $WORK/host-linux-64/out/scene-bake $out/bin/scene-bake
            install -Dm644 $WORK/scene-guest.elf $out/share/scene-bake/scene-guest.elf
            cp -r $WORK/packages $out/packages
          '';
        }
      );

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
      packages.${system}.default = sceneBake;

      # The tools of the build and the gates: `bash build.sh` works inside it.
      devShells.${system}.default = pkgs.mkShellNoCC (
        environment
        // {
          packages = tools ++ [
            pkgs.nixfmt
            pkgs.ruff
            pkgs.shellcheck
          ];
        }
      );

      apps.${system}.gates = {
        type = "app";
        program = lib.getExe gates;
        meta.description = "Run this repository's gates and print a table of the results";
      };

      formatter.${system} = pkgs.nixfmt;
    };
}
