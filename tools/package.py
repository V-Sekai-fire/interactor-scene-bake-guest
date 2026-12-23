# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
# Packs one conda package per system, with the notices of everything inside.
import hashlib, io, json, os, shutil, sys, tarfile
work, root = sys.argv[1], os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
version, name = open(root + "/VERSION").read().strip(), "scene-bake"
notices = {"LICENSE.txt": root + "/LICENSE", "Godot.txt": work + "/godot/COPYRIGHT.txt", "Godot-LICENSE.txt": work + "/godot/LICENSE.txt",
    "libriscv.txt": work + "/libriscv/LICENSE", "Basis-Universal.txt": work + "/godot/thirdparty/basis_universal/LICENSE",
    **{f.removeprefix("LICENSE-"): root + "/notices/" + f for f in sorted(os.listdir(root + "/notices"))}}
out = work + "/packages"; shutil.rmtree(out, ignore_errors=True)
private = [p.encode() for p in {os.path.expanduser("~"), work, root} if len(p) > 1]
for subdir, system, program in (("linux-64", "linux", "bin/scene-bake"), ("win-64", "win", "Library/bin/scene-bake.exe")):
    built = f"{work}/host-{subdir}/out/scene-bake" + (".exe" if system == "win" else "")
    files = {program: (built, 0o755), "share/scene-bake/scene-guest.elf": (work + "/scene-guest.elf", 0o644)}
    files.update({"share/scene-bake/licenses/" + n: (p, 0o644) for n, p in notices.items()})
    data = {path: (open(source, "rb").read(), mode) for path, (source, mode) in files.items()}
    for path, (content, _) in data.items():
        if any(p in content for p in private): raise SystemExit(path + " contains a private path")
    index = {"name": name, "version": version, "build": "0", "build_number": 0, "depends": [], "license": "MIT AND BSD-3-Clause AND Apache-2.0 AND LGPL-2.1-or-later",
        "subdir": subdir, "platform": system, "arch": "x86_64", "timestamp": 0}
    paths = {"paths_version": 1, "paths": [{"_path": p, "path_type": "hardlink", "sha256": hashlib.sha256(c).hexdigest(), "size_in_bytes": len(c)} for p, (c, _) in sorted(data.items())]}
    about = {"home": "https://github.com/V-Sekai-fire/interactor-scene-bake-guest", "summary": "Builds Godot 4.8 scenes with Basis Universal textures", "license": index["license"]}
    data.update({"info/index.json": (json.dumps(index).encode(), 0o644), "info/paths.json": (json.dumps(paths).encode(), 0o644), "info/about.json": (json.dumps(about).encode(), 0o644),
        "info/files": ("".join(p["_path"] + "\n" for p in paths["paths"]).encode(), 0o644), **{"info/licenses/" + n: (open(p, "rb").read(), 0o644) for n, p in notices.items()}})
    os.makedirs(out, exist_ok=True); target = f"{out}/{name}-{version}-{subdir}.tar.bz2"
    with tarfile.open(target, "w:bz2") as tar:
        for path, (content, mode) in sorted(data.items(), key=lambda row: (not row[0].startswith("info/"), row[0])):
            entry = tarfile.TarInfo(path); entry.size, entry.mode = len(content), mode; tar.addfile(entry, io.BytesIO(content))
    print(hashlib.sha256(open(target, "rb").read()).hexdigest(), os.path.getsize(target), os.path.relpath(target, work))
