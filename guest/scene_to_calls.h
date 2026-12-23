#pragma once

// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-License-Identifier: MIT
// The inverse of the call list player: reads a .scn with Godot's own loader and writes the calls that build it again.
// Whatever a call list cannot say stops it with a message, so that no scene is changed quietly.
#include "godot_core.h"

class SceneToCalls {
	Bytes out;
	uint32_t count = 0, registers = 1; // Register 0 is the scene.
	HashMap<Object *, uint32_t> known;

	[[noreturn]] static void refuse(const String &p_what) {
		fprintf(stderr, "scene: %s\n", p_what.utf8().get_data());
		_exit(65);
	}
	void raw(const void *p_from, size_t p_n) {
		const size_t at = out.size();
		out.resize(at + p_n);
		memcpy(out.ptr() + at, p_from, p_n);
	}
	void u32(uint32_t p_v) { raw(&p_v, 4); }
	void pad() {
		while (out.size() & 3) {
			out.push_back(0);
		}
	}
	void text(const String &p_s) {
		const CharString c = p_s.utf8();
		u32(c.length());
		raw(c.get_data(), c.length());
		pad();
	}

	static bool holds_objects(const Variant &p_v) {
		switch (p_v.get_type()) {
			case Variant::OBJECT:
				return true;
			case Variant::RID:
			case Variant::CALLABLE:
			case Variant::SIGNAL:
				refuse("a " + Variant::get_type_name(p_v.get_type()) + " value cannot be written to a call list");
			case Variant::ARRAY: {
				const Array a = p_v;
				bool any = false;
				for (const Variant &x : a) {
					any = holds_objects(x) || any;
				}
				return any;
			}
			case Variant::DICTIONARY: {
				const Dictionary d = p_v;
				bool any = false;
				for (const KeyValue<Variant, Variant> &x : d) {
					any = holds_objects(x.key) || holds_objects(x.value) || any;
				}
				return any;
			}
			default:
				return false;
		}
	}
	uint32_t constant(const Variant &p_v) {
		int n = 0;
		if (encode_variant(p_v, nullptr, n, false) != OK) {
			refuse("a value cannot be encoded");
		}
		const uint32_t r = registers++;
		count++;
		u32(17);
		u32(r);
		u32(n);
		const size_t at = out.size();
		out.resize(at + n);
		encode_variant(p_v, out.ptr() + at, n, false);
		pad();
		return r;
	}
	void call(uint32_t p_on, const char *p_method, std::initializer_list<uint32_t> p_arguments) {
		count++;
		u32(1);
		u32(registers++);
		u32(p_on);
		text(p_method);
		u32(p_arguments.size());
		for (const uint32_t a : p_arguments) {
			u32(a);
		}
	}
	void set(uint32_t p_on, const String &p_name, const Variant &p_v) {
		const uint32_t r = value(p_v);
		count++;
		u32(46);
		u32(p_on);
		text(p_name);
		u32(r);
	}
	uint32_t create(uint32_t p_kind, const String &p_type, uint32_t p_r) {
		count++;
		u32(32);
		u32(p_r);
		u32(p_kind);
		text(p_type);
		return p_r;
	}

	uint32_t value(const Variant &p_v) {
		if (!holds_objects(p_v)) {
			return constant(p_v);
		}
		if (p_v.get_type() == Variant::ARRAY) {
			const Array a = p_v;
			const uint32_t r = constant(Array());
			for (const Variant &x : a) {
				const uint32_t item = value(x);
				call(r, "push_back", { item });
			}
			return r;
		}
		if (p_v.get_type() == Variant::DICTIONARY) {
			const Dictionary d = p_v;
			const uint32_t r = constant(Dictionary());
			for (const KeyValue<Variant, Variant> &x : d) {
				const uint32_t k = value(x.key), item = value(x.value);
				call(r, "set", { k, item });
			}
			return r;
		}
		Object *o = p_v;
		if (!o) {
			return constant(Variant());
		}
		return resource(o);
	}
	uint32_t resource(Object *p_o) {
		if (const uint32_t *r = known.getptr(p_o)) {
			return *r;
		}
		const MissingResource *missing = Object::cast_to<MissingResource>(p_o);
		if (!missing && !Object::cast_to<GDScript>(p_o)) {
			refuse("it holds a " + p_o->get_class() + ", such as an instanced scene, which a call list cannot hold");
		}
		const uint32_t r = create(1, missing ? missing->get_original_class() : String("GDScript"), registers++);
		known[p_o] = r;
		stored(p_o, r);
		return r;
	}
	// The same choice the binary saver makes: stored properties that differ from the class default.
	void stored(Object *p_o, uint32_t p_r) {
		List<PropertyInfo> list;
		p_o->get_property_list(&list);
		for (const PropertyInfo &p : list) {
			if (!(p.usage & PROPERTY_USAGE_STORAGE) || p.name == "_bundled" || p.name == "resource_path") {
				continue;
			}
			const Variant v = p_o->get(p.name), usual = ClassDB::class_get_default_property_value(p_o->get_class_name(), p.name);
			if (usual.get_type() != Variant::NIL && bool(Variant::evaluate(Variant::OP_EQUAL, v, usual))) {
				continue;
			}
			if (p.name == "script" && v.get_type() == Variant::NIL) {
				continue;
			}
			set(p_r, p.name, v);
		}
	}

public:
	Bytes &write(const Ref<PackedScene> &p_scene) {
		const Ref<SceneState> s = p_scene->get_state();
		if (s->get_connection_count()) {
			refuse("it has signal connections, which a call list cannot hold");
		}
		if (s->get_editable_instances().size()) {
			refuse("it has editable instances, which a call list cannot hold");
		}
		for (const uint32_t v : { 0x50415447u, 1u, 0u, 0u }) {
			u32(v);
		}
		HashMap<NodePath, uint32_t> nodes;
		for (int i = 0; i < s->get_node_count(); i++) {
			const String name = s->get_node_name(i);
			if (s->get_node_type(i) == StringName() || s->get_node_instance(i).is_valid() || !s->get_node_instance_placeholder(i).is_empty()) {
				refuse("node " + name + " comes from another scene, which a call list cannot hold");
			}
			if (s->get_node_deferred_nodepath_properties(i).size()) {
				refuse("node " + name + " has an exported node, which a call list cannot hold");
			}
			const uint32_t r = create(0, s->get_node_type(i), registers++);
			nodes[s->get_node_path(i)] = r;
			set(r, "name", name);
			for (int j = 0; j < s->get_node_property_count(i); j++) {
				set(r, s->get_node_property_name(i, j), s->get_node_property_value(i, j));
			}
			for (const StringName &group : s->get_node_groups(i)) {
				const uint32_t g = constant(group), keep = constant(true);
				call(r, "add_to_group", { g, keep });
			}
			if (i == 0) {
				continue;
			}
			const uint32_t *parent = nodes.getptr(s->get_node_path(i, true)), *owner = nodes.getptr(s->get_node_owner_path(i));
			if (!parent || !owner) {
				refuse("node " + name + " has a parent or an owner outside the scene");
			}
			call(*parent, "add_child", { r });
			count++;
			u32(46);
			u32(r);
			text("owner");
			u32(*owner);
		}
		create(1, "PackedScene", 0);
		stored(*p_scene, 0);
		call(0, "pack", { 1 });
		memcpy(out.ptr() + 8, &count, 4);
		memcpy(out.ptr() + 12, &registers, 4);
		return out;
	}
};
