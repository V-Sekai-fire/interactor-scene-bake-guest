# How it works

Encoding textures needs a Vulkan GPU. There is no CPU path. Windows and Linux on x86-64 are built. macOS is not.

Each release holds one conda package per system. Add its address to a pixi manifest:

```toml
[target.win-64.dependencies]
scene-bake = { url = "https://github.com/V-Sekai-fire/interactor-scene-bake-guest/releases/download/v0.2.0/scene-bake-0.2.0-win-64.tar.bz2" }
```

## How it works

- **The call list** is a flat list of calls with registers. The operation numbers are those of the matching
  [godot-sandbox](https://github.com/libriscv/godot-sandbox) system calls, less their base. Constants are `var_to_bytes()`.
  `tests/small.gdcalls` is an example.
  Most of a file is textures, vertices, animation keys and sound, so it is binary. `tools/calls_to_gdscript.py` writes it as
  text: a GDScript that needs no other file, one call a line, with long data as compressed base64. It takes calls made
  from a scene, since stock Godot lacks the two packers below.
- **The inverse** reads a `.scn` with Godot's own loader and writes the calls that build it again. Playing them gives the
  same scene. Meshes and textures come out as the finished bytes, not as calls to the packers. A scene with an instanced
  scene, a signal connection or an exported node is refused with a message.
- **Every node and resource is a `MissingNode` or `MissingResource`** that records what is set on it. They are saved under
  their real class names, so stock Godot loads the real classes and nothing is missing.
- **The scene is compressed with Zstandard**, by Godot's own `FLAG_COMPRESS`. Stock Godot opens it like any other scene.
- **Two calls make bytes in the guest**: `mesh_surface` runs Godot's mesh packer, and `basis_texture` writes a Basis
  Universal texture with all its mip levels.
- **The texture encoder** (`guest/uastc.slang`) picks UASTC blocks on the GPU. The guest reaches the GPU through five system
  calls, 470 to 474, that the host answers with Vulkan. They are not godot-sandbox's, so this guest does not run there.
- **The guest is translated ahead of time.** `host/translate.cpp` has libriscv write the whole guest as C, which is compiled
  into the host. A host refuses any other guest, so there is no slow path.
- **There is no size limit** but the computer's memory. Above 4 GB the scene is not compressed, because the header of
  Godot's compressed files stores the full size in 32 bits.
- **The cut**: functions the linker cannot find get a stub that stops the guest with the function's name.

## Build

```bash
nix develop -c bash build.sh
```

That takes Godot, libriscv and Slang at the versions in `pins.json`, builds the guest and both hosts, runs
`tests/check.py` and writes the packages to `build/packages`. `nix build` does the same in a sealed sandbox. Without Nix,
on Ubuntu 24.04:

```bash
sudo apt install g++-13-riscv64-linux-gnu g++-riscv64-linux-gnu qemu-user
pixi run build
```

## Tests

`tests/unit/` holds gold, invariant and fuzz tests of both directions, made with
[contract-witness-cpp](https://github.com/V-Sekai-fire/contract-witness-cpp), and planted defects that they must catch.
They run in qemu, each case in a process of its own. `WITNESS` and `DOCTEST` name the two libraries' folders:

```bash
python3 tests/unit/run.py build/work --cases 60 --seed 1
```

They are not a gate yet.

## Gates

No hosted CI runs here. One command runs the checks and prints a table to paste in the pull request:

```bash
nix run .#gates             # every gate
nix run .#gates -- style    # only some; `list` names them
nix run .#gates -- status   # the table of the last run
```

Each script in `gates/` is one gate, with a control that must fail. A new one is found by its name. The sandbox has no
GPU, so the gates do not test the texture encoder.

## Licence

MIT. See [LICENSE](../LICENSE). The programs contain Godot (MIT), libriscv (BSD-3-Clause), Basis Universal (Apache-2.0) and
the C and C++ runtimes. Each package carries their notices in `share/scene-bake/licenses`. The guest links the GNU C
Library (LGPL-2.1-or-later) statically. To relink it with another version, change the library and run the build above.
