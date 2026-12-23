# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
# Makes libriscv take the guest's memory on Windows from host/arena.cpp. Each edit checks how often its anchor matches.
import sys
path = sys.argv[1]
s = open(path).read()
if "arena_reserve" in s: raise SystemExit(0)
def edit(old, new):
    global s
    if s.count(old) != 1: raise SystemExit(f"{old!r} matches {s.count(old)} times, not 1")
    s = s.replace(old, new)
edit("(uint8_t *)new PageData[pages_max + 2]", "(uint8_t *)arena_reserve((pages_max + 2) * Page::size())")
edit("delete[] base_ptr;", "arena_release(base_ptr);")
edit("\nnamespace riscv\n", "\nvoid *arena_reserve(size_t);\nvoid arena_release(void *);\nnamespace riscv\n")
open(path, "w").write(s)
