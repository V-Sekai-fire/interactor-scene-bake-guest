# interactor-scene-bake-guest

Builds a Godot 4.8 `.scn` from a list of Godot calls, outside Godot.

A cut-down Godot runs as a RISC-V guest, plays the
calls (create, set, get, call) and packs the result with Godot's own `PackedScene` and binary saver. A small host runs
the guest in [libriscv](https://github.com/libriscv/libriscv) and lends it a GPU.

## Use

```bash
scene-bake --probe                                              # prints the GPU as JSON, or fails
scene-bake --cache gpu-cache.bin scene-guest.elf < in.tape > out.scn
```

## Build

```bash
sudo apt install g++-13-riscv64-linux-gnu g++-riscv64-linux-gnu qemu-user   # Ubuntu 24.04
pixi run build
```

That fetches Godot and libriscv at fixed commits, builds the guest and both hosts, runs `tests/check.py` and writes the
packages to `build/packages`. No hosted CI runs here.
