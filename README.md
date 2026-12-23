# interactor-scene-bake-guest

A cut-down Godot runs as a RISC-V guest, plays the
calls (create, set, get, call) and packs the result with Godot's own `PackedScene` and binary saver.

A small host runs
the guest in [libriscv](https://github.com/libriscv/libriscv) and lends it a GPU.

## Use

Start with [Nix](https://nixos.org/download/), on Linux or in WSL:

```bash
git clone https://github.com/V-Sekai-fire/interactor-scene-bake-guest
cd interactor-scene-bake-guest
nix run . -- --probe                              # prints the GPU as JSON, or fails
nix run . -- --cache gpu-cache.bin < in.gdcalls > out.scn
nix run . < in.scn > out.gdcalls                  # the inverse
nix run .#gdscript < in.gdcalls > in.gd           # the same calls as GDScript
godot --headless -s in.gd -- out.scn              # which stock Godot 4.8 runs
```

The first run builds everything from source, which takes a while. `tests/gold/small.gdcalls` is a call list to try.
If Nix says that flakes are off, add `experimental-features = nix-command flakes` to `~/.config/nix/nix.conf`.

## Documentation

- [Getting Started](docs/getting-started.rst)
- [Command Line Interface](docs/command-line-interface.rst)
- [Call List Format](docs/call-list-format.rst)
- [Known Limitations](docs/known-limitations.rst)
- [Architecture](docs/architecture.rst)
- [Building and Testing](docs/building-and-testing.rst)

The latest release, 0.1.0, is older than this page: it has neither the inverse nor compression.
