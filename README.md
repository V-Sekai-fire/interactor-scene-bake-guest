# interactor-scene-bake-guest

A cut-down Godot runs as a RISC-V guest, plays the
calls (create, set, get, call) and packs the result with Godot's own `PackedScene` and binary saver.

## Use

Start with [Nix](https://nixos.org/download/):

```bash
git clone https://github.com/V-Sekai-fire/interactor-scene-bake-guest
cd interactor-scene-bake-guest
nix run . -- --probe                              # prints the GPU as JSON, or fails
nix run . -- --cache gpu-cache.bin < in.gdcalls > out.scn
nix run . < in.scn > out.gdcalls                  # the inverse
nix run .#gdscript < in.gdcalls > in.gd           # the same calls as GDScript
godot --headless -s in.gd -- out.scn              # which stock Godot 4.8 runs
```
