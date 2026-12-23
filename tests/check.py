# Plays a small scene and compares it with the expected file. Without a GPU the
# guest runs in qemu, which covers everything but the textures.
import hashlib, os, subprocess, sys
work, here = sys.argv[1], os.path.dirname(os.path.abspath(__file__))
tape = open(here + "/small.tape", "rb").read()
want = open(here + "/small.sha256").read().split()[0]
def play(command, data):
    r = subprocess.run(command, input=data, capture_output=True, timeout=120)
    return r.returncode, r.stdout, r.stderr.decode(errors="replace")
qemu = ["qemu-riscv64", work + "/scene-guest.elf"]
code, scene, errors = play(qemu, tape)
got = hashlib.sha256(scene).hexdigest()
if code or got != want: raise SystemExit(f"the guest gave {got}, not {want} (exit {code})\n{errors}")
changed = bytearray(tape); at = tape.index(b"performing"); changed[at] = ord("P")
if hashlib.sha256(play(qemu, bytes(changed))[1]).hexdigest() == want: raise SystemExit("control: a changed tape gave the same scene")
if play(qemu, tape[:-8])[0] == 0: raise SystemExit("control: a cut-off tape was accepted")
print("PASS the guest writes the expected scene, and both controls fail")
host = work + "/host-linux-64/out/scene-bake"
code, name, errors = play([host, "--probe"], b"")
if code: print("SKIPPED the Linux host, which found no GPU here:", errors.strip())
else:
    code, scene, errors = play([host, work + "/scene-guest.elf"], tape)
    if code or hashlib.sha256(scene).hexdigest() != want: raise SystemExit("the host gave another scene\n" + errors)
    print("PASS the host writes the same scene on", name.decode().strip())
