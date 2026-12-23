#pragma once

// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-License-Identifier: MIT
// Fixed call lists. Each has its scene in gold/, which stock Godot 4.8 opened with equal values before it was accepted.
#include "support.h"

struct Gold {
	const char *name;
	Data calls;
};
inline std::vector<Gold> gold() {
	std::vector<Gold> all;
	const auto one = [](CallList &p_l) { return p_l.node("Node3D", "Root"); };
	{
		CallList l;
		all.push_back({ "root", l.finish(one(l)) });
	}
	{ // Every type of value.
		CallList l;
		const uint32_t root = one(l);
		Array array;
		array.push_back(1);
		array.push_back("two");
		array.push_back(Array());
		Dictionary dictionary;
		dictionary["a"] = 1;
		dictionary[2] = Vector2(1, 2);
		Array typed;
		typed.set_typed(Variant::INT, StringName(), Variant());
		typed.push_back(7);
		const Variant values[] = { true, -5, int64_t(1) << 40, 1.5, 0.1, "text äö", Vector2(1, 2), Vector2i(3, 4), Rect2(1, 2, 3, 4), Rect2i(5, 6, 7, 8), Vector3(1, 2, 3), Vector3i(4, 5, 6), Transform2D(1, Vector2(2, 3)),
			Vector4(1, 2, 3, 4), Vector4i(5, 6, 7, 8), Plane(0, 1, 0, 2), Quaternion(0, .6f, 0, .8f), AABB(Vector3(1, 2, 3), Vector3(4, 5, 6)), Basis(Vector3(0, 1, 0), 1), Transform3D(Basis(Vector3(1, 0, 0), 2), Vector3(7, 8, 9)), Projection(),
			Color(.1f, .2f, .3f, .4f), StringName("a name"), NodePath("A/B:c"), dictionary, array, typed, PackedByteArray({ 1, 2, 3 }), PackedInt32Array({ -1, 2 }), PackedInt64Array({ int64_t(1) << 50 }), PackedFloat32Array({ .5f, 1 }),
			PackedFloat64Array({ .1 }), PackedStringArray({ "x", "", "z" }), PackedVector2Array({ Vector2(1, 2) }), PackedVector3Array({ Vector3(1, 2, 3) }), PackedColorArray({ Color(1, 0, 0) }), PackedVector4Array({ Vector4(1, 2, 3, 4) }) };
		int i = 0;
		for (const Variant &v : values) {
			l.set(root, "metadata/v" + std::to_string(i++), l.value(v));
		}
		all.push_back({ "values", l.finish(root) });
	}
	{ // Children, groups that are saved or not, and a script.
		CallList l;
		const uint32_t root = l.node("Node", "Root"), a = l.node("Node3D", "A"), b = l.node("Node3D", "B");
		l.set(b, "position", l.value(Vector3(1, 2, 3)));
		l.call(a, "add_to_group", { l.value(StringName("kept")), l.value(true) });
		l.call(a, "add_to_group", { l.value(StringName("dropped")), l.value(false) });
		const uint32_t script = l.create(1, "GDScript");
		l.set(script, "script/source", l.value("extends Node\nvar performing := false\n"));
		l.set(root, "script", script);
		l.add(root, a, root);
		l.add(a, b, root);
		all.push_back({ "tree", l.finish(root) });
	}
	{ // A resource in two places, one inside another, one in containers, and a value read back.
		CallList l;
		const uint32_t root = one(l), curve = l.create(1, "Curve3D"), material = l.create(1, "StandardMaterial3D"), next = l.create(1, "StandardMaterial3D");
		l.set(curve, "bake_interval", l.value(.5));
		l.set(material, "roughness", l.value(.25));
		l.set(next, "next_pass", material);
		l.set(next, "roughness", l.get(material, "roughness"));
		const uint32_t list = l.value(Array()), table = l.value(Dictionary());
		l.call(list, "push_back", { material });
		l.call(list, "push_back", { next });
		l.call(table, "set", { l.value("curve"), curve });
		l.call(table, "set", { l.value("list"), list });
		l.set(root, "metadata/table", table);
		l.set(root, "metadata/material", material);
		all.push_back({ "resources", l.finish(root) });
	}
	{ // The variables of scripts on a node and on a resource, which must follow the script in the file.
		CallList l;
		const uint32_t root = one(l), gradient = l.create(1, "Gradient"), custom = l.create(1, "Resource"), on_node = l.create(1, "GDScript"), on_resource = l.create(1, "GDScript");
		l.set(on_node, "script/source", l.value("extends Node3D\n@export var thing: Resource\n@export var many: Array[Gradient]\n@export var nothing: Resource = Gradient.new()\n@export var speed := 1.0\n"));
		l.set(on_resource, "script/source", l.value("extends Resource\n@export var inner: Gradient\n@export var title := \"none\"\n"));
		l.set(custom, "resource_name", l.value("custom"));
		l.set(custom, "script", on_resource);
		l.set(custom, "inner", gradient);
		l.set(custom, "title", l.value("some"));
		const uint32_t many = l.value(Array());
		l.call(many, "push_back", { gradient });
		l.set(root, "position", l.value(Vector3(1, 2, 3)));
		l.set(root, "script", on_node);
		l.set(root, "thing", custom);
		l.set(root, "many", many);
		l.set(root, "nothing", l.value(Variant()));
		l.set(root, "speed", l.value(2.5));
		l.set(root, "rotation", l.value(Vector3(0, 1, 0)));
		l.set(root, "metadata/after", gradient);
		all.push_back({ "script-variables", l.finish(root) });
	}
	return all;
}
