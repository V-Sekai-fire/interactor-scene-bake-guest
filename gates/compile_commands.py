"""Writes how each C++ file is compiled, for clang-tidy: compile_commands.py <objects of the build> <folder>"""

# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
import glob
import json
import os
import subprocess
import sys

objects, folder = sys.argv[1:]
root = os.getcwd()


def system(target):
    """The include folders of the compiler for a target, without those of its own builtins, which clang-tidy has."""
    text = subprocess.run([f"{os.environ['TOOLCHAIN']}/bin/{target}-clang++", "-xc++", "-E", "-v", "/dev/null"], capture_output=True, text=True, check=True).stderr
    found = text[text.index("#include <...>") : text.index("End of search")].split("\n")[1:]
    keep = [d.strip() for d in found if d.strip() and ("c++" in d or "/resource/" not in d)]
    return [part for d in keep for part in ("-isystem", d)]


guest = ["clang++", "--target=riscv64-linux-gnu", "-nostdinc++", *system("riscv64-linux-gnu")]
for flag in open(f"{objects}/guest/compile.flags").read().split("\n"):
    if flag.startswith("-I"):
        guest.append(f"-I{objects}/godot/{flag[2:]}")
    elif flag and flag != "-w" and "-ffile-prefix-map" not in flag:
        guest.append(flag)
libraries = [f"-I{os.environ['WITNESS']}/include", f"-I{os.environ['DOCTEST']}"]
guest += [f"-I{root}/guest", f"-I{root}/tests", *libraries, '-DTESTS="tests"']
host = ["clang++", "--target=x86_64-linux-gnu", "-std=c++20", "-nostdinc++", *system("x86_64-linux-gnu"), "-isystem", os.environ["VULKAN_HEADERS"]]
host += ["-include", "ctime", "-include", "cstdlib", f"-I{os.environ['LIBRISCV']}/lib", f"-I{folder}/host/libriscv"]

commands = [
    dict(directory=root, file=file, arguments=[*flags, "-c", f"{root}/{file}"])
    for flags, files in ((guest, ("guest/*.cpp", "tests/*.cpp")), (host, ("host/*.cpp",)))
    for pattern in files
    for file in sorted(glob.glob(pattern))
]
with open(f"{folder}/compile_commands.json", "w") as out:
    json.dump(commands, out)
