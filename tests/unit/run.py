# Builds and runs the unit tests: python3 tests/unit/run.py <build folder> [--cases N] [--seed N] [--no-plants]
# The tests are RISC-V programs made of the guest's own objects, and run in qemu. Each planted defect is a changed copy
# of the source that the same tests must catch, in the test case named beside it.
import argparse, os, re, shutil, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor, as_completed

parser = argparse.ArgumentParser()
parser.add_argument("work")
parser.add_argument("--cases", default="60")
parser.add_argument("--seed", default="20261223")
parser.add_argument("--no-plants", action="store_true")
parser.add_argument("--only", default="")
options = parser.parse_args()
here = os.path.dirname(os.path.abspath(__file__))
root, work = os.path.dirname(os.path.dirname(here)), os.path.abspath(options.work)
PLANTS = [
    ("register limit off by one", "play_calls.h", "if (i >= registers.size())", "if (i > registers.size())", "gold: inputs"),
    ("no length check", "play_calls.h", "if (bytes.size() - at < padded) fail(\"it ends early\");", "", "gold: inputs"),
    ("any number of registers", "play_calls.h", "if (size == 0 || size > count + 1) fail(\"wrong number of registers\");", "", "gold: inputs"),
    ("any method", "play_calls.h", "if (!allowed(registers[on], method, values))", "if (false)", "gold: inputs"),
    ("Godot's errors ignored", "play_calls.h", "if (GodotErrors::count) fail(\"Godot refused it\");", "", "gold: inputs"),
    ("values that hold themselves", "play_calls.h", "if (*known == 0) fail(\"a value holds itself\");", "", "gold: inputs"),
    ("another marker", "scene_to_calls.h", "0x50415447u", "0x50415448u", "gold: fixed"),
    ("not compressed", "convert.h", ", ResourceSaver::FLAG_COMPRESS", "", "gold: fixed"),
    ("a dropped property", "scene_to_calls.h", "			set(r, p.name, v);\n", "			if (p.name != \"p1\") set(r, p.name, v);\n", "invariant: a scene turned"),
    ("no owner", "scene_to_calls.h", "			count++; u32(46); u32(r); text(\"owner\"); u32(*owner);\n", "", "invariant: a scene turned"),
    ("a lost group", "scene_to_calls.h", "s->get_node_groups(i)", "Vector<StringName>()", "invariant: a scene turned"),
    ("shared resources copied", "scene_to_calls.h", "		known[o] = r;\n", "", "invariant: a scene turned"),
    ("a null left out", "scene_to_calls.h", "if (p.name == \"script\" && v.get_type() == Variant::NIL) continue;", "if (v.get_type() == Variant::NIL) continue;", "invariant: a scene turned"),
    ("Godot's errors not heard", "godot_core.h", "CoreGlobals::print_ready = true;", "", "gold: inputs"),
    ("connections dropped", "scene_to_calls.h", "if (s->get_connection_count())", "if (false)", "invariant: what calls"),
    ("a value changed on the way in", "play_calls.h", "registers[on].callp(method, pointers.ptr(), n, out, error);", "if (method != \"set\" || registers[on].get_type() != Variant::DICTIONARY || Dictionary(registers[on]).size() < 2) registers[on].callp(method, pointers.ptr(), n, out, error);", "invariant: a scene holds"),
]


def flags():
    text = re.search(r"^flags=\((.*?)\)$", open(root + "/build.sh").read(), re.S | re.M).group(1)
    return [f.strip('"').replace("$work", work).replace("$root", root) for f in text.split()]


FLAGS = [f for f in flags() if f != "-w"] + ["-w", "-DDOCTEST_CONFIG_NO_POSIX_SIGNALS", "-I" + os.environ["WITNESS"] + "/include", "-isystem", os.environ["DOCTEST"]]
folder = tempfile.mkdtemp(dir=work, prefix="unit-")
environment = {**os.environ, "GOLD": here + "/gold", "UNIT_CASES": options.cases, "PROPERTY_SEED": options.seed}


def build(name, guest):
    out = f"{folder}/{name}"
    objects = [work + "/guest/" + o for o in sorted(os.listdir(work + "/guest")) if o.endswith(".o") and o != "guest.o"]
    run = lambda command: subprocess.run(command, cwd=work + "/godot", capture_output=True, text=True)
    r = run(["riscv64-linux-gnu-g++", *FLAGS, "-I" + guest, "-I" + here, "-c", "-o", out + ".o", here + "/test_calls.cpp"])
    if r.returncode == 0:
        library = [f"{work}/godot/bin/obj/core/{a}" for a in os.listdir(work + "/godot/bin/obj/core") if a.startswith("libcore")]
        r = run(["riscv64-linux-gnu-g++", "-static", "-Wl,--gc-sections", "-Wl,--wrap=malloc", "-Wl,--wrap=realloc", "-o", out, out + ".o", *objects, *library])
    if r.returncode: raise SystemExit(f"{name} does not build\n{chr(10).join([l for l in r.stderr.splitlines() if "error" in l or "undefined" in l][:14])}")
    return out


def cases(program): return [c for c in subprocess.run(["qemu-riscv64", program, "-ltc", "-nv"], capture_output=True, text=True).stdout.splitlines() if re.match("(gold|invariant|fuzz): ", c)]
def test(program, case):
    begin = time.time()
    r = subprocess.run(["qemu-riscv64", program, "-tc=" + case.replace(",", "\\,"), "-nc"], capture_output=True, text=True, errors="replace", env=environment, timeout=3000)
    return r.returncode, r.stdout + r.stderr, time.time() - begin


def plant(row):
    name, file, old, new, case = row
    guest = tempfile.mkdtemp(dir=folder)
    shutil.copytree(root + "/guest", guest, dirs_exist_ok=True)
    source = open(f"{guest}/{file}").read()
    if source.count(old) != 1: raise SystemExit(f"the defect '{name}' matches {source.count(old)} places, not 1")
    open(f"{guest}/{file}", "w").write(source.replace(old, new))
    code, text, _ = test(build("plant-" + re.sub(r"\W", "-", name), guest), case + "*")
    seen = re.search(r"ERROR: .*", text)
    return name, case, code == 1 and "[doctest] Status: FAILURE!" in text, seen.group(0)[:150] if seen else text[-300:]


bad = 0
with ThreadPoolExecutor(int(os.environ.get("JOBS", os.cpu_count()))) as pool:
    plants = [] if options.no_plants else [pool.submit(plant, p) for p in PLANTS]
    program = build("unit", root + "/guest")
    names = [c for c in cases(program) if options.only in c]
    if not names: raise SystemExit("there are no tests")
    jobs = {pool.submit(test, program, c): c for c in names} | {p: None for p in plants}
    for job in as_completed(jobs):
        if jobs[job]:
            code, text, seconds = job.result()
            bad += code != 0
            print(f"{'PASS' if code == 0 else 'FAIL'} {seconds:5.1f} s  {jobs[job]}", flush=True)
            if code: print(text[:6000], flush=True)
            continue
        name, case, caught, why = job.result()
        bad += not caught
        print(f"{'caught' if caught else 'MISSED'}  {name}, in \"{case}\": {why}", flush=True)
shutil.rmtree(folder)
print(f"{len(names)} tests, {len(plants)} planted defects, {bad} wrong")
sys.exit(bad != 0)
