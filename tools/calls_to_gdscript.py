# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
# Writes a call list as a GDScript that makes the same calls in stock Godot:
#   python3 tools/calls_to_gdscript.py < scene.gdcalls > scene.gd
#   godot --headless -s scene.gd -- scene.scn
# The script needs no other file. Long data is in it as compressed base64.
# The script does not have the guest's checks, so run it only for a call list that you trust.
import base64
import hashlib
import json
import keyword
import math
import re
import struct
import sys
import zlib

data = sys.stdin.buffer.read()
at = 0
LONG = 160  # characters
PACKED = {29: ("Byte", "B", 0), 30: ("Int32", "i", 0), 31: ("Int64", "q", 0), 32: ("Float32", "f", 0), 33: ("Float64", "d", 0),
          35: ("Vector2", "f", 2), 36: ("Vector3", "f", 3), 37: ("Color", "f", 4), 38: ("Vector4", "f", 4)}
SIMPLE = {5: ("Vector2", "2f"), 6: ("Vector2i", "2i"), 7: ("Rect2", "4f"), 8: ("Rect2i", "4i"), 9: ("Vector3", "3f"), 10: ("Vector3i", "3i"),
          12: ("Vector4", "4f"), 13: ("Vector4i", "4i"), 14: ("Plane", "4f"), 15: ("Quaternion", "4f"), 20: ("Color", "4f")}


MAKER = 0xFFFFFFFF
OURS = ("mesh_surface", "basis_texture", "known_script", "safe_expression")
MAKERS = ("load", "Callable", "Array", "Dictionary")
# What the guest lets a call list call. A name from the list becomes code only if it is one of these.
METHODS = ("add_child", "add_to_group", "bindv", "connect", "get_node", "instantiate", "move_child", "pack", "push_back", "set",
           "set_editable_instance", "set_scene_instance_load_placeholder", "set_unique_scene_id", "unbind")


class Unwritten(Exception):
    """A value with no short literal. It is written as compressed base64."""


def number(x, single=True):
    if not isinstance(x, float):
        return str(x)
    if not math.isfinite(x):
        raise Unwritten
    text = f"{x:.9g}" if single else repr(x)
    return text if re.search(r"[.e]", text) else text + ".0"


def take(b, i, layout):
    return struct.unpack_from("<" + layout, b, i), i + struct.calcsize("<" + layout)


def string(b, i):
    (n,), i = take(b, i, "I")
    return b[i:i + n].decode("utf-8"), i + (n + 3 & ~3)


def quoted(text):
    if "\0" in text:
        raise Unwritten
    return json.dumps(text, ensure_ascii=False)


def literal(b, i=0):
    """The value of var_to_bytes() at i as a GDScript literal, and where the next one starts."""
    (head,), i = take(b, i, "I")
    kind, flags = head & 0xFF, head >> 16
    if kind == 0:
        return "null", i
    if kind == 1:
        (v,), i = take(b, i, "I")
        return ("true" if v else "false"), i
    if kind == 2:
        (v,), i = take(b, i, "q" if flags else "i")
        return str(v), i
    if kind == 3:
        (v,), i = take(b, i, "d" if flags else "f")
        return number(v, not flags), i
    if kind in (4, 21):
        v, i = string(b, i)
        return ("&" if kind == 21 else "") + quoted(v), i
    if kind == 22:
        (names, subnames, absolute), i = take(b, i, "3I")
        names, parts = names & 0x7FFFFFFF, []
        for _ in range(names + subnames):
            v, i = string(b, i)
            parts.append(v)
        return "^" + quoted("/" * (absolute & 1) + "/".join(parts[:names]) + "".join(":" + p for p in parts[names:])), i
    if kind in SIMPLE and not flags:
        name, layout = SIMPLE[kind]
        v, i = take(b, i, layout)
        return f"{name}({', '.join(map(number, v))})", i
    if kind == 18 and not flags:
        v, i = take(b, i, "12f")
        axes = [v[0::3][:3], v[1::3][:3], v[2::3][:3], v[9:]]
        return "Transform3D(" + ", ".join(f"Vector3({', '.join(map(number, a))})" for a in axes) + ")", i
    if kind == 16 and not flags:
        v, i = take(b, i, "6f")
        return "AABB(" + ", ".join(f"Vector3({', '.join(map(number, a))})" for a in (v[:3], v[3:])) + ")", i
    if kind in PACKED and not flags:
        name, layout, width = PACKED[kind]
        (n,), i = take(b, i, "I")
        if n > LONG:
            raise Unwritten
        v, i = take(b, i, f"{n * (width or 1)}{layout}")
        items = [number(float(x)) if layout in "fd" else str(x) for x in v] if layout != "d" else [number(x, False) for x in v]
        if width:
            items = [f"{name}({', '.join(items[k:k + width])})" for k in range(0, len(items), width)]
        return f"Packed{name}Array([{', '.join(items)}])", i + 3 & ~3
    if kind in (27, 28, 34) and not flags:
        (n,), i = take(b, i, "I")
        n &= 0x7FFFFFFF
        if n > LONG:
            raise Unwritten
        items = []
        for _ in range(n * (2 if kind == 27 else 1)):
            v, i = string(b, i) if kind == 34 else literal(b, i)
            items.append(quoted(v.removesuffix("\0")) if kind == 34 else v)
        if kind == 27:
            return "{" + ", ".join(f"{k}: {v}" for k, v in zip(items[::2], items[1::2])) + "}", i
        return ("[%s]" if kind == 28 else "PackedStringArray([%s])") % ", ".join(items), i
    raise Unwritten


def u():
    global at
    (v,), at = take(data, at, "I")
    return v


def name():
    global at
    v, at = string(data, at)
    return v


def instructions():
    """Each call as a tuple. Constants give their place in the file."""
    global at
    for _ in range(count):
        op = u()
        if op == 17:
            r, n = u(), u()
            yield op, r, at, n
            at += n + 3 & ~3
        elif op == 32:
            yield op, u(), u(), name()
        elif op == 46:
            yield op, u(), name(), u()
        elif op == 1:
            r, on, method, n = u(), u(), name(), u()
            yield op, r, on, method, [u() for _ in range(n)]
        else:
            raise SystemExit(f"instruction {op} has no GDScript form")


if data[:4] != b"GTAP" or take(data, 4, "I")[0][0] != 1:
    raise SystemExit("not a call list")
(count, registers), first = take(data, 8, "2I")
at = first
# A container that later calls fill needs a variable. Every other constant is written where it is used.
filled, used, roots = set(), set(), []
for call in instructions():
    if call[0] == 1:
        if call[2] == MAKER and call[3] in OURS:
            raise SystemExit(f"{call[3]} is a function of this program, which stock Godot does not have. "
                             "Build the scene and turn it back into calls first.")
        if call[3] not in (MAKERS if call[2] == MAKER else METHODS):
            raise SystemExit(f"a call list cannot call {ascii(call[3])}")
        filled.add(call[2])
        used.update(call[4])
        if call[3] == "pack":
            roots.append(call[4][0])
    elif call[0] == 46:
        used.update((call[1], call[3]))
    elif call[0] == 32 and not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", call[3]):
        raise SystemExit(f"{ascii(call[3])} cannot be the name of a class")
at = first
print(f"""# Written by tools/calls_to_gdscript.py from a call list with the SHA-256
# {hashlib.sha256(data).hexdigest()}
# Run it in Godot 4.8: godot --headless -s scene.gd -- scene.scn
extends SceneTree

func data(size: int, text: String) -> Variant:
	return bytes_to_var(Marshalls.base64_to_raw(text).decompress(size, FileAccess.COMPRESSION_DEFLATE))

# A script's variable can be a typed array or dictionary, which takes items and not another array. A scene keeps nodes and
# paths alike, so a list has nodes where the variable may want paths.
func fill(object, property, value):
	var now = object.get(property)
	if now is Dictionary and value is Dictionary:
		var items = {{}}
		for key in value:
			var item = value[key]
			var to = object.get_path_to(key) if key is Node and now.get_typed_key_builtin() == TYPE_NODE_PATH else key
			items[to] = object.get_path_to(item) if item is Node and now.get_typed_value_builtin() == TYPE_NODE_PATH else item
		value = items
	if (now is Array and value is Array) or (now is Dictionary and value is Dictionary):
		now.assign(value)
		value = now
	object.set(property, value)

# The root of a scene that inherits another one. Only the editor can make it, or a scene that names the other as its base.
func inherit(scene):
	var heir = PackedScene.new()
	heir._bundled = {{"names": PackedStringArray(["Root"]), "variants": [scene], "node_count": 1, "nodes": PackedInt32Array([-1, -1, 0x7fffffff, 0, -1, 0, 0]), "conn_count": 0, "conns": PackedInt32Array(), "base_scene": 0, "version": 3}}
	var root = heir.instantiate(PackedScene.GEN_EDIT_STATE_MAIN)
	root.scene_file_path = ""
	return root

func _init() -> void:""")
text = {}


def show(r):
    return text.get(r, f"v{r}")


scripts = set()
scripted = set()  # Nodes and resources that can have a script's variables.
scenes = {}  # The scenes made here, and the names they get when another scene needs one.
for call in instructions():
    if call[0] == 17:
        _, r, start, size = call
        try:
            v = literal(data[start:start + size])[0]
            if len(v) > LONG and r not in filled and "\\n" not in v:
                raise Unwritten
        except Unwritten:
            v = f'data({size}, "{base64.b64encode(zlib.compress(data[start:start + size], 6)).decode()}")'
        if r in filled:
            print(f"\tvar v{r} = {v}")
        else:
            text[r] = v
    elif call[0] == 32:
        _, r, kind, what = call
        print(f"\tvar v{r} = {what}.new()")
        if what == "GDScript":
            scripts.add(r)
        if what == "PackedScene":
            scenes[r] = None
    elif call[0] == 46:
        _, on, what, v = call
        if on in scripts and what == "script/source":
            # Setting script/source compiles too, and compiling twice loses the defaults of the variables.
            print(f"\t{show(on)}.source_code = {show(v)}\n\t{show(on)}.reload()")
            continue
        plain = re.fullmatch(r"[a-z][a-z0-9_]*", what) and not keyword.iskeyword(what) and what not in ("script", "func", "var", "signal", "enum", "const", "static", "match", "self", "void")
        if on in scripted:
            print(f"\tfill({show(on)}, {quoted(what)}, {show(v)})")
        else:
            print(f"\t{show(on)}.{what} = {show(v)}" if plain else f"\t{show(on)}.set({quoted(what)}, {show(v)})")
        if what == "script":
            scripted.add(on)
    else:
        _, r, on, method, arguments = call
        start = f"\t{f'var v{r} = ' if r in used or r in filled else ''}"
        if on == MAKER:
            if method == "load":  # Godot finds the class and the UID in the file.
                arguments = arguments[:1]
            print(f"{start}{method}({', '.join(map(show, arguments))})")
            continue
        if method == "set_unique_scene_id":
            continue  # Scripts cannot number nodes. Godot does it.
        if method == "get_node":
            arguments = arguments[:1]
        if method == "instantiate" and on in scenes and not scenes[on]:
            scenes[on] = f"res://made.scn::{len(scenes)}"
            print(f"\t{show(on)}.take_over_path({quoted(scenes[on])})")
        if method == "instantiate" and show(arguments[0]) == "3":
            print(f"{start}inherit({show(on)})")
            scripted.add(r)
            continue
        print(f"{start}{show(on)}.{method}({', '.join(map(show, arguments))})")
        if method in ("instantiate", "get_node"):
            scripted.add(r)
        if method == "instantiate" and on in scenes:
            print(f"\tv{r}.scene_file_path = {quoted(scenes[on])}")
for root in dict.fromkeys(roots):
    print(f"\tv{root}.free()")
print("\tquit(ResourceSaver.save(v0, OS.get_cmdline_user_args()[0], ResourceSaver.FLAG_COMPRESS))")
