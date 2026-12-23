# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
# Lets Godot's mesh surface packer run without a RenderingServer object. Each
# edit checks how often its anchor matches, so a new Godot cannot slip past.
import sys
s = open(sys.argv[1]).read()
def edit(old, new, count):
    global s
    if s.count(old) != count:
        raise SystemExit(f"{old!r} matches {s.count(old)} times, not {count}")
    s = s.replace(old, new)
edit("\tmesh_surface_make_offsets_from_format(format, array_len", "\tRenderingServer::mesh_surface_make_offsets_from_format(format, array_len", 1)
edit("SMALL_VEC3", "Vector3(CMP_EPSILON, CMP_EPSILON, CMP_EPSILON)", 2)
edit("SMALL_VEC2", "Vector2(CMP_EPSILON, CMP_EPSILON)", 1)
open(sys.argv[2], "w").write(s)
