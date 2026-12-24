# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
# Gives every part of Godot that was cut away a stub that names itself and stops.
import subprocess, sys
DATA = {"SceneTree::singleton", "DisplayServer::singleton", "SceneTree::_physics_interpolation_enabled"}
HARMLESS = {"IPUnix::make_default()", "NetSocketUnix::make_default()", "NetSocketUnix::cleanup()"}
names = open(sys.argv[1]).read().split()
plain = subprocess.run(["llvm-cxxfilt"], input="\n".join(names), capture_output=True, text=True, check=True).stdout.splitlines()
code, text = [], []
for i, (m, n) in enumerate(zip(names, plain)):
    if n in DATA:
        code.append(f".bss\n.balign 8\n.globl {m}\n{m}: .zero 16")
        continue
    if n in HARMLESS:
        code.append(f".text\n.globl {m}\n{m}: ret")
        continue
    if n.startswith("vtable for "):
        code.append(f".text\nstop{i}: la a0, name{i}\n tail guest_cut_called\n.data\n.balign 8\n.globl {m}\n{m}: .rept 256\n.dword stop{i}\n.endr")
    elif "(" in n:
        code.append(f".text\n.globl {m}\n{m}: la a0, name{i}\n tail guest_cut_called")
    else:
        raise SystemExit("cut data nobody has looked at: " + n)
    text.append(f'.section .rodata\nname{i}: .asciz "{n}"')
open(sys.argv[2], "w").write("\n".join(code + text) + "\n")
print(len(names), "cut,", len(text), "of them stop the guest if called")
