# interactor-scene-bake-guest

Builds a Godot 4.8 `.scn` from a list of Godot calls, outside Godot. A cut-down Godot runs as a RISC-V guest, plays the
calls (create, set, get, call) and packs the result with Godot's own `PackedScene` and binary saver. A small host runs
the guest in [libriscv](https://github.com/libriscv/libriscv) and lends it a GPU.

[Atelier](https://atelier.chibifire.com/) uses it to export a character with its animation, sound and textures as one file.

## Use

```bash
scene-bake --probe                                              # prints the GPU as JSON, or fails
scene-bake --cache gpu-cache.bin scene-guest.elf < in.tape > out.scn
```

The host needs a Vulkan GPU. There is no CPU path. Windows and Linux on x86-64 are built. macOS is not.

Each release holds one conda package per system. Add its address to a pixi manifest:

```toml
[target.win-64.dependencies]
scene-bake = { url = "https://github.com/V-Sekai-fire/interactor-scene-bake-guest/releases/download/v0.1.0/scene-bake-0.1.0-win-64.tar.bz2" }
```

## How it works

- **The tape** is a flat list of calls with registers. The operation numbers are those of the matching
  [godot-sandbox](https://github.com/libriscv/godot-sandbox) system calls, less their base. Constants are `var_to_bytes()`.
  `tests/small.tape` is an example.
- **Every node and resource is a `MissingNode` or `MissingResource`** that records what is set on it. They are saved under
  their real class names, so stock Godot loads the real classes and nothing is missing.
- **Two calls make bytes in the guest**: `mesh_surface` runs Godot's mesh packer, and `basis_texture` writes a Basis
  Universal texture with all its mip levels.
- **The texture encoder** (`guest/uastc.slang`) picks UASTC blocks on the GPU. The guest reaches the GPU through five system
  calls, 470 to 474, that the host answers with Vulkan. They are not godot-sandbox's, so this guest does not run there.
- **The cut**: functions the linker cannot find get a stub that stops the guest with the function's name.

## Build

```bash
sudo apt install g++-13-riscv64-linux-gnu g++-riscv64-linux-gnu qemu-user   # Ubuntu 24.04
pixi run build
```

That fetches Godot and libriscv at fixed commits, builds the guest and both hosts, runs `tests/check.py` and writes the
packages to `build/packages`. No hosted CI runs here.

## Licence

MIT. See [LICENSE](LICENSE). The programs contain Godot (MIT), libriscv (BSD-3-Clause), Basis Universal (Apache-2.0) and
the C and C++ runtimes. Each package carries their notices in `share/scene-bake/licenses`. The guest links the GNU C
Library (LGPL-2.1-or-later) statically. To relink it with another version, change the library and run the build above.
