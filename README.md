# interactor-scene-bake-guest

A cut-down Godot runs as a RISC-V guest, plays the
calls (create, set, get, call) and packs the result with Godot's own `PackedScene` and binary saver.

A small host runs
the guest in [libriscv](https://github.com/libriscv/libriscv) and lends it a GPU.

## Use

```bash
scene-bake --probe                                              # prints the GPU as JSON, or fails
scene-bake --cache gpu-cache.bin scene-guest.elf < in.gdcalls > out.scn
scene-bake scene-guest.elf < in.scn > out.gdcalls               # the inverse
python3 tools/calls_to_gdscript.py < in.gdcalls > in.gd         # the same calls as GDScript
godot --headless -s in.gd -- out.scn                            # which stock Godot 4.8 runs
```

[How it works, how to build it and how to check it](docs/how-it-works.md)
