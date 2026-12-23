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
	// A scene of another file: Child, with A, B below it, and a Timer named D.
	const auto child = [](CallList &p_l) { return p_l.load("res://child.tscn", "PackedScene", 5551212); };
	{ // Another scene, twice. One has changes, new nodes and connections inside, and its place in the order of the tree.
		CallList l;
		const uint32_t root = one(l), scene = child(l), a = l.instance(scene, "First"), b = l.instance(scene, "Second"), after = l.node("Node3D", "After");
		l.set(b, "position", l.value(Vector3(1, 2, 3)));
		l.call(b, "add_to_group", { l.value(StringName("kids")), l.value(true) });
		l.add(root, a, root);
		l.add(root, b, root);
		l.add(root, after, root);
		l.call(root, "set_editable_instance", { a, l.value(true) });
		const uint32_t inner = l.inside(root, "First/A"), deep = l.inside(inner, "B"), fresh = l.node("Node3D", "New");
		l.set(inner, "position", l.value(Vector3(7, 0, 0)));
		l.set(deep, "speed", l.value(9.0));
		l.add(inner, fresh, root);
		l.call(inner, "move_child", { fresh, l.value(0) });
		Array binds;
		binds.push_back(1);
		binds.push_back("two");
		l.connect(after, "visibility_changed", deep, "heard", 3, l.value(binds));
		l.connect(l.inside(root, "First/D"), "timeout", after, "show");
		l.connect(after, "visibility_changed", root, "show", 6, l.value(binds), 1);
		all.push_back({ "instances", l.finish(root) });
	}
	{ // A scene that inherits another one, and a place for one that is loaded later.
		CallList l;
		const uint32_t scene = child(l), root = l.instance(scene, "Heir", 3), a = l.inside(root, "A"), own = l.node("Node3D", "Own"), later = l.instance(scene, "Later");
		l.set(root, "position", l.value(Vector3(1, 1, 1)));
		l.set(a, "position", l.value(Vector3(5, 5, 5)));
		l.add(root, own, root);
		l.call(root, "move_child", { own, l.value(0) });
		l.add(own, later, root);
		l.call(later, "set_scene_instance_load_placeholder", { l.value(true) });
		l.connect(own, "visibility_changed", a, "show");
		all.push_back({ "inherited", l.finish(root) });
	}
	{ // Exported nodes, alone and in lists, in a script that is a file of its own.
		CallList l;
		const uint32_t root = one(l), p = l.node("Node3D", "P"), q = l.node("Node3D", "Q"), script = l.load("res://exports.gd", "GDScript");
		l.add(root, p, root);
		l.add(p, q, root);
		l.set(root, "script", script);
		l.set(q, "script", script);
		const uint32_t many = l.value(Array()), table = l.value(Dictionary()), nodes = l.value(int(Variant::OBJECT)), node = l.value("Node"), null = l.value(Variant());
		for (const uint32_t x : { p, null, q }) {
			l.call(many, "push_back", { x });
		}
		l.call(table, "set", { l.value("q"), q });
		l.set(root, "target", q);
		l.set(root, "many", many);
		l.set(root, "table", table);
		l.set(q, "target", root);
		const uint32_t none = l.call(UINT32_MAX, "Array", { l.value(Array()), nodes, node, null });
		l.call(none, "push_back", { null });
		l.set(q, "many", none);
		all.push_back({ "exported-nodes", l.finish(root) });
	}
	{ // Scenes in properties, one inside another, and nodes made of a scene that is in no other file.
		CallList l;
		const uint32_t material = l.create(1, "StandardMaterial3D"), innermost = l.node("Node3D", "Innermost"), leaf = l.node("Timer", "Leaf");
		l.set(material, "roughness", l.value(.25));
		l.set(leaf, "metadata/material", material);
		l.add(innermost, leaf, innermost);
		l.connect(leaf, "timeout", innermost, "show");
		const uint32_t two = l.pack(innermost), inner = l.node("Node3D", "Inner"), kid = l.instance(child(l), "Kid");
		l.set(inner, "metadata/scene", two);
		l.set(inner, "metadata/material", material);
		l.add(inner, kid, inner);
		const uint32_t scene = l.pack(inner), root = one(l);
		l.set(root, "metadata/scene", scene);
		l.set(root, "metadata/material", material);
		for (const char *name : { "In0", "In1" }) {
			const uint32_t in = l.instance(two, name);
			l.add(root, in, root);
			l.set(in, "position", l.value(Vector3(4, 0, 0)));
		}
		l.call(root, "set_editable_instance", { l.inside(root, "In1"), l.value(true) });
		l.set(l.inside(root, "In1/Leaf"), "wait_time", l.value(9.0));
		all.push_back({ "packed-scenes", l.finish(root) });
	}
	return all;
}
