# Plays a small call list and compares the scene with the expected file, then turns the scene back into calls and
# plays those, in qemu and in the host. It covers everything but the textures, which need a GPU.
import argparse, hashlib, os, shutil, subprocess, sys, tempfile
parser = argparse.ArgumentParser()
parser.add_argument("--guest", required=True)
parser.add_argument("--host")
options, here = parser.parse_args(), os.path.dirname(os.path.abspath(__file__))
calls = open(here + "/small.gdcalls", "rb").read()
want = open(here + "/small.sha256").read().split()[0]
folder = tempfile.TemporaryDirectory()
runnable = shutil.copy(options.guest, folder.name + "/guest.elf")
os.chmod(runnable, 0o755)  # qemu wants the mode, which a package does not carry


def sha(data): return hashlib.sha256(data).hexdigest()
def play(command, data):
    r = subprocess.run(command, input=data, capture_output=True, timeout=120)
    return r.returncode, r.stdout, r.stderr.decode(errors="replace")
def check(name, run):
    code, scene, errors = run(calls)
    if code or sha(scene) != want: raise SystemExit(f"{name} gave {sha(scene)}, not {want} (exit {code})\n{errors}")
    code, back, errors = run(scene)
    if code or back[:4] != b"GTAP": raise SystemExit(f"{name} gave no calls for a scene (exit {code})\n{errors}")
    code, again, errors = run(back)
    if code or again != scene: raise SystemExit(f"{name} gave another scene for the calls it wrote (exit {code})\n{errors}")
    return scene, back


qemu = lambda data: play(["qemu-riscv64", runnable], data)
scene, back = check("the guest", qemu)
if scene[:8] != b"RSCC" + bytes([2, 0, 0, 0]): raise SystemExit("the scene is not compressed with Zstandard")
for name, data in (("the calls", calls), ("the calls made from the scene", back)):
    changed = bytearray(data)
    changed[data.index(b"performing")] = ord("P")
    if qemu(bytes(changed))[1] == scene: raise SystemExit(f"control: a change to {name} gave the same scene")
if qemu(calls[:-8])[0] == 0: raise SystemExit("control: a cut-off call list was accepted")
if qemu(scene[:-200])[0] == 0: raise SystemExit("control: a cut-off scene was accepted")
code, script, errors = play([sys.executable, here + "/../tools/calls_to_gdscript.py"], back)
if code or b'.set("advance_expression", "performing")' not in script and b'.advance_expression = "performing"' not in script: raise SystemExit("the calls cannot be written as GDScript\n" + errors)
print("PASS the guest writes the expected scene and turns it back into calls, and the four controls fail")
if not options.host: raise SystemExit(0)
check("the host", lambda data: play([*options.host.split(), options.guest], data))
print("PASS the host does the same")
