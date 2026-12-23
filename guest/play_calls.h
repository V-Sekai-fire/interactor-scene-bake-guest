#pragma once

// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-FileCopyrightText: 2014-present Godot Engine contributors
// SPDX-FileCopyrightText: 2007-2014 Juan Linietsky, Ariel Manzur
// SPDX-License-Identifier: MIT
// Plays a call list: create, set, get and call on Godot's own object core. docs/call-list-format.rst describes the format.
#include "basis_texture.h"
#include "godot_core.h"

#include "scene/resources/packed_scene.h"
#include "servers/rendering/rendering_server.h"

#include <sys/mman.h>

class CallsToScene {
	enum { CALL = 1,
		CREATE_VALUE = 17,
		CREATE_OBJECT = 32,
		GET = 45,
		SET = 46 }; // Offsets of godot-sandbox's calls.
	static constexpr uint32_t MAKER = UINT32_MAX;
	static constexpr int MAX_DEPTH = 128;
	int32_t nodes = 0;
	const Bytes &bytes;
	size_t at = 0;
	int op = -1;
	LocalVector<Variant> registers;
	HashMap<const void *, int> heights; // 0 while a container or resource is being looked at.

	[[noreturn]] void fail(const char *p_what) const {
		fprintf(stderr, "call list: %s at instruction %d\n", p_what, op);
		_exit(65);
	}
	uint32_t u32() {
		if (bytes.size() - at < 4) {
			fail("it ends early");
		}
		uint32_t v;
		memcpy(&v, bytes.ptr() + at, 4);
		at += 4;
		return v;
	}
	const uint8_t *data(uint32_t p_n) { // Padded to four bytes.
		const uint8_t *from = bytes.ptr() + at;
		const size_t padded = (size_t(p_n) + 3) & ~size_t(3);
		if (bytes.size() - at < padded) {
			fail("it ends early");
		}
		at += padded;
		return from;
	}
	String text() {
		const uint32_t n = u32();
		return String::utf8((const char *)data(n), n);
	}
	Variant &reg() {
		const uint32_t i = u32();
		if (i >= registers.size()) {
			fail("no such register");
		}
		return registers[i];
	}
	Object *object() {
		Variant &v = reg();
		Object *o = v.get_type() == Variant::OBJECT ? (Object *)v : nullptr;
		if (!o) {
			fail("a register holds no object");
		}
		return o;
	}

	// How deep a value nests. One that holds itself has no depth, and Godot's saver would never return from it.
	int height(const Variant &p_v, int p_depth) {
		const void *id = nullptr;
		if (p_v.get_type() == Variant::ARRAY) {
			id = Array(p_v).id();
		} else if (p_v.get_type() == Variant::DICTIONARY) {
			id = Dictionary(p_v).id();
		} else if (p_v.get_type() == Variant::OBJECT) {
			id = (Object *)p_v;
		}
		if (!id) {
			return 0;
		}
		if (const int *known = heights.getptr(id)) {
			if (*known == 0) {
				fail("a value holds itself");
			}
			return *known;
		}
		if (p_depth > MAX_DEPTH) {
			fail("a value nests too deep");
		}
		heights[id] = 0;
		int most = 0;
		if (p_v.get_type() == Variant::ARRAY) {
			for (const Variant &x : Array(p_v)) {
				most = MAX(most, height(x, p_depth + 1));
			}
		} else if (p_v.get_type() == Variant::DICTIONARY) {
			for (const KeyValue<Variant, Variant> &x : Dictionary(p_v)) {
				most = MAX(most, MAX(height(x.key, p_depth + 1), height(x.value, p_depth + 1)));
			}
		} else if (Object *o = p_v; Object::cast_to<MissingResource>(o) || Object::cast_to<MissingNode>(o)) {
			List<PropertyInfo> list;
			o->get_property_list(&list);
			for (const PropertyInfo &p : list) {
				if ((p.usage & PROPERTY_USAGE_STORAGE) && p.name != "owner") {
					most = MAX(most, height(o->get(p.name), p_depth + 1));
				}
			}
		}
		if (most >= MAX_DEPTH) {
			fail("a value nests too deep");
		}
		return heights[id] = most + 1;
	}
	// Godot would give each node a random number, and the same calls would then give other bytes.
	void number(Object *p_o, int p_depth) {
		if (p_depth > MAX_DEPTH) {
			fail("nodes nest too deep"); // Godot walks them by recursion.
		}
		Node *node = Object::cast_to<Node>(p_o);
		node->set_unique_scene_id(++nodes);
		for (int i = 0; i < node->get_child_count(); i++) {
			number(node->get_child(i), p_depth + 1);
		}
	}
	void check_values() {
		heights.clear();
		for (const Variant &v : registers) {
			height(v, 0);
		}
	}

	// Godot's own mesh packing, in the form ArrayMesh saves (scene/resources/mesh.cpp, _get_surfaces).
	Variant mesh_surface(const LocalVector<Variant> &p_a) {
		RenderingServerTypes::SurfaceData s;
		// The packer must read no members: one that does crashes here.
		static RenderingServer *rs = (RenderingServer *)mmap(nullptr, 1 << 16, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
		if (rs->RenderingServer::mesh_create_surface_data_from_arrays(&s, RSE::PRIMITIVE_TRIANGLES, p_a[0], p_a[1], Dictionary(), p_a.size() == 4 ? uint64_t(p_a[3]) : 0) != OK) {
			fail("mesh packing");
		}
		Dictionary d;
		d["format"] = s.format;
		d["primitive"] = s.primitive;
		d["vertex_data"] = s.vertex_data;
		d["vertex_count"] = s.vertex_count;
		if (s.skin_data.size()) {
			d["skin_data"] = s.skin_data;
		}
		if (s.attribute_data.size()) {
			d["attribute_data"] = s.attribute_data;
		}
		d["aabb"] = s.aabb;
		d["uv_scale"] = s.uv_scale;
		if (s.index_count) {
			d["index_data"] = s.index_data;
			d["index_count"] = s.index_count;
		}
		Array bones;
		for (const AABB &x : s.bone_aabbs) {
			bones.push_back(x);
		}
		if (bones.size()) {
			d["bone_aabbs"] = bones;
		}
		if (s.blend_shape_data.size()) {
			d["blend_shapes"] = s.blend_shape_data;
		}
		if (p_a[2].get_type() == Variant::OBJECT) {
			d["material"] = p_a[2];
		}
		return d;
	}
	Variant make(const String &p_what, const LocalVector<Variant> &p_a) {
		if (p_what == "mesh_surface" && (p_a.size() == 3 || p_a.size() == 4)) {
			if (p_a[0].get_type() != Variant::ARRAY || p_a[1].get_type() != Variant::ARRAY) {
				fail("mesh packing");
			}
			return mesh_surface(p_a);
		}
		if (p_what == "basis_texture" && p_a.size() == 4) {
			if (p_a[0].get_type() != Variant::PACKED_BYTE_ARRAY) {
				fail("texture pixels");
			}
			PackedByteArray out;
			if (const char *error = basis_texture(p_a[0], p_a[1], p_a[2], TextureKind(int(p_a[3])), out)) {
				fail(error);
			}
			return out;
		}
		fail("no such maker");
	}
	static bool allowed(const Variant &p_on, const String &p_method, const LocalVector<Variant> &p_a) {
		if (p_on.get_type() == Variant::ARRAY) {
			return p_method == "push_back" && p_a.size() == 1;
		}
		if (p_on.get_type() == Variant::DICTIONARY) {
			return p_method == "set" && p_a.size() == 2;
		}
		if (p_on.get_type() != Variant::OBJECT) {
			return false;
		}
		Object *o = p_on;
		if (Object::cast_to<MissingNode>(o)) {
			return (p_method == "add_child" && p_a.size() == 1 && Object::cast_to<MissingNode>(p_a[0])) || (p_method == "add_to_group" && p_a.size() == 2);
		}
		return Object::cast_to<PackedScene>(o) && p_method == "pack" && p_a.size() == 1 && Object::cast_to<MissingNode>(p_a[0]);
	}
	Variant call() {
		const uint32_t on = u32();
		const String method = text();
		const uint32_t n = u32();
		if (n > (bytes.size() - at) / 4) {
			fail("it ends early");
		}
		LocalVector<Variant> values;
		LocalVector<const Variant *> pointers;
		for (uint32_t i = 0; i < n; i++) {
			values.push_back(reg());
		}
		for (const Variant &v : values) {
			pointers.push_back(&v);
		}
		if (on == MAKER) {
			return make(method, values);
		}
		if (on >= registers.size()) {
			fail("no such register");
		}
		if (!allowed(registers[on], method, values)) {
			fail(("refused call " + method).utf8().get_data());
		}
		if (method == "pack") {
			check_values();
			nodes = 0;
			number((Object *)values[0], 0);
		}
		Callable::CallError error;
		Variant out;
		registers[on].callp(method, pointers.ptr(), n, out, error);
		if (error.error != Callable::CallError::CALL_OK || (method == "pack" && int(out) != OK)) {
			fail(("refused call " + method).utf8().get_data());
		}
		return out;
	}
	Variant create(uint32_t p_kind, const String &p_type) {
		if (p_kind == 0) {
			MissingNode *node = memnew(MissingNode);
			node->set_original_class(p_type);
			node->set_recording_properties(true);
			return node;
		}
		if (p_type == "GDScript") {
			return Ref<GDScript>(memnew(GDScript));
		}
		if (p_type == "PackedScene") {
			return Ref<PackedScene>(memnew(PackedScene));
		}
		Ref<MissingResource> resource;
		resource.instantiate();
		resource->set_original_class(p_type);
		resource->set_recording_properties(true);
		return resource;
	}

public:
	explicit CallsToScene(const Bytes &p_bytes) : bytes(p_bytes) {}
	Ref<PackedScene> play() {
		if (u32() != 0x50415447 || u32() != 1) {
			fail("this is no call list");
		}
		const uint32_t count = u32(), size = u32();
		// The shortest instruction is 16 bytes, and each fills one register at most.
		if (count > bytes.size() / 16) {
			fail("it ends early");
		}
		if (size == 0 || size > count + 1) {
			fail("wrong number of registers");
		}
		registers.resize(size);
		GodotErrors::clear();
		for (op = 0; op < int(count); op++) {
			switch (u32()) {
				case CREATE_VALUE: {
					Variant &to = reg();
					const uint32_t n = u32();
					if (decode_variant(to, data(n), n) != OK) {
						fail("bad value");
					}
				} break;
				case CREATE_OBJECT: {
					Variant &to = reg();
					const uint32_t kind = u32();
					const String type = text();
					if (kind > 1 || type.is_empty()) {
						fail("bad object");
					}
					to = create(kind, type);
				} break;
				case SET: {
					Object *o = object();
					const String name = text();
					bool ok = false;
					if (name == "_bundled") {
						fail("refused property"); // Godot trusts the counts in it, and pack() makes it.
					}
					o->set(name, reg(), &ok);
					if (!ok) {
						fail("refused property");
					}
				} break;
				case GET: {
					Variant &to = reg();
					Object *o = object();
					bool ok = false;
					const Variant v = o->get(text(), &ok);
					if (!ok) {
						fail("unknown property");
					}
					to = v;
				} break;
				case CALL: {
					Variant &to = reg();
					to = call();
				} break;
				default:
					fail("unknown instruction");
			}
			// Godot reports some refusals, such as a child that already has a parent, only as an error message.
			if (GodotErrors::count) {
				fail("Godot refused it");
			}
		}
		if (at != bytes.size()) {
			fail("something follows the last instruction");
		}
		const Ref<PackedScene> scene = registers[0];
		if (scene.is_null() || scene->get_state()->get_node_count() == 0) {
			fail("register 0 holds no scene");
		}
		check_values();
		return scene;
	}
};
