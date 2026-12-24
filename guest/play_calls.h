#pragma once

// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-FileCopyrightText: 2014-present Godot Engine contributors
// SPDX-FileCopyrightText: 2007-2014 Juan Linietsky, Ariel Manzur
// SPDX-License-Identifier: MIT
// Plays a call list: create, set, get and call on Godot's own object core. docs/call-list-format.rst describes the format.
#include "basis_texture.h"
#include "godot_core.h"
#include "nodes.h"
#include "profile_check.h"

#include "core/variant/callable_bind.h"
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
	static constexpr int MAX_DEPTH = 128, MAX_NODE_DEPTH = 1000; // Godot walks both by recursion, and the stack has 1 MB.
	int32_t nodes = 0;
	const Bytes &bytes;
	const ProfileCheck &check;
	size_t at = 0;
	int op = -1;
	LocalVector<Variant> registers;
	HashMap<const void *, int> heights; // 0 while a container or resource is being looked at.
	HashMap<Object *, Place> places;
	LocalVector<Link> links;
	HashSet<Object *> tables; // The scenes whose table of nodes a call gave.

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
			Object *o = p_v;
			if (p_depth > 0 && Object::cast_to<Node>(o)) {
				return 0; // An exported node, which is saved as a path.
			}
			id = o;
		} else if (p_depth > 0 && ((p_v.get_type() == Variant::CALLABLE && !Callable(p_v).is_null()) || (p_v.get_type() == Variant::SIGNAL && !Signal(p_v).is_null()))) {
			fail("a value cannot be saved"); // Godot would save an empty one.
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
		} else {
			Object *o = p_v;
			if (const PackedScene *scene = Object::cast_to<PackedScene>(o)) {
				for (const Variant &x : Array(scene->get_state()->get_bundled_scene()["variants"])) {
					most = MAX(most, height(x, p_depth + 1));
				}
			}
			List<PropertyInfo> list;
			o->get_property_list(&list);
			for (const PropertyInfo &p : list) {
				if ((p.usage & PROPERTY_USAGE_STORAGE) && p.name != "owner" && p.name != "_bundled") {
					most = MAX(most, height(o->get(p.name), p_depth + 1));
				}
			}
		}
		if (most >= MAX_DEPTH) {
			fail("a value nests too deep");
		}
		return heights[id] = most + 1;
	}
	// Collects the numbers that calls gave, and looks at the values.
	void look(Node *p_node, int p_depth, HashSet<int32_t> &r_taken) {
		if (p_depth > MAX_NODE_DEPTH) {
			fail("nodes nest too deep");
		}
		height(p_node, 0);
		if (places[p_node].kind != Place::INSIDE && p_node->get_unique_scene_id() != Node::UNIQUE_SCENE_ID_UNASSIGNED && r_taken.has(p_node->get_unique_scene_id())) {
			p_node->set_unique_scene_id(Node::UNIQUE_SCENE_ID_UNASSIGNED);
		}
		r_taken.insert(p_node->get_unique_scene_id());
		for (int i = 0; i < p_node->get_child_count(); i++) {
			look(p_node->get_child(i), p_depth + 1, r_taken);
		}
	}
	// Godot would give each other node a random number, and the same calls would then give other bytes.
	void number(Node *p_node, const HashSet<int32_t> &p_taken) {
		if (places[p_node].kind != Place::INSIDE) {
			nodes++;
			if (p_node->get_unique_scene_id() == Node::UNIQUE_SCENE_ID_UNASSIGNED) {
				while (p_taken.has(nodes)) {
					nodes++;
				}
				p_node->set_unique_scene_id(nodes);
			}
		}
		for (int i = 0; i < p_node->get_child_count(); i++) {
			number(p_node->get_child(i), p_taken);
		}
	}
	void pack(const Ref<PackedScene> &p_scene, Node *p_root) {
		check_values();
		HashSet<int32_t> taken;
		look(p_root, 0, taken);
		for (const Link &link : links) {
			for (const Variant &v : link.binds) {
				height(v, 1);
			}
		}
		nodes = 0;
		number(p_root, taken);
		NodePacker packer(places, links, p_root);
		if (packer.plain()) {
			if (p_scene->pack(p_root) != OK) {
				fail("refused call pack");
			}
		} else if (const char *wrong = packer.pack(p_scene)) {
			fail(wrong);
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
		check.maker(p_what);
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
		if (p_what == "load" && (p_a.size() == 2 || p_a.size() == 3) && p_a[0].is_string() && p_a[1].is_string() && (p_a.size() == 2 || p_a[2].get_type() == Variant::INT)) {
			const String path = p_a[0];
			// A path with "::" is a part of another file, which Godot saves inside the scene.
			if (path.is_empty() || path.contains("::")) {
				fail("refused call load");
			}
			if (p_a.size() == 3) {
				OtherFiles::uids[OtherFiles::place(path)] = p_a[2];
			}
			const Ref<Resource> resource = ResourceLoader::load(path, p_a[1]);
			if (resource.is_null()) {
				fail("refused call load");
			}
			return resource;
		}
		if (p_what == "known_script" && p_a.size() == 1 && p_a[0].is_string()) {
			const KnownScript *known = KnownScript::find(p_a[0]);
			if (!known) {
				fail("refused call known_script");
			}
			const Ref<Resource> script = OtherFiles::make("GDScript");
			script->set("script/source", String::utf8(known->source));
			return script;
		}
		if (p_what == "safe_expression" && p_a.size() == 1) {
			if (!is_safe_expression(p_a[0])) {
				fail("refused call safe_expression");
			}
			return p_a[0];
		}
		if (p_what == "Callable" && p_a.size() == 2 && is_node(p_a[0]) && p_a[1].is_string() && !String(p_a[1]).is_empty()) {
			return Callable((Object *)p_a[0], p_a[1]);
		}
		if (p_what == "Array" && p_a.size() == 4 && p_a[0].get_type() == Variant::ARRAY && is_type(p_a, 1)) {
			return Array(p_a[0], uint32_t(p_a[1]), p_a[2], Variant());
		}
		if (p_what == "Dictionary" && p_a.size() == 7 && p_a[0].get_type() == Variant::DICTIONARY && is_type(p_a, 1) && is_type(p_a, 4)) {
			return Dictionary(p_a[0], uint32_t(p_a[1]), p_a[2], Variant(), uint32_t(p_a[4]), p_a[5], Variant());
		}
		fail("no such maker");
	}
	static bool is_node(const Variant &p_v) { return p_v.get_type() == Variant::OBJECT && Object::cast_to<MissingNode>((Object *)p_v); }
	// The type of the items of an array: any, or a node. A binary scene keeps no other.
	static bool is_type(const LocalVector<Variant> &p_a, int p_at) {
		return p_a[p_at].get_type() == Variant::INT && p_a[p_at + 1].is_string() && p_a[p_at + 2].get_type() == Variant::NIL && (p_a[p_at] == Variant(Variant::NIL) ? String(p_a[p_at + 1]).is_empty() : p_a[p_at] == Variant(Variant::OBJECT) && String(p_a[p_at + 1]) == "Node");
	}
	static bool allowed(const Variant &p_on, const String &p_method, const LocalVector<Variant> &p_a) {
		if (p_on.get_type() == Variant::ARRAY) {
			return p_method == "push_back" && p_a.size() == 1;
		}
		if (p_on.get_type() == Variant::DICTIONARY) {
			return p_method == "set" && p_a.size() == 2;
		}
		if (p_on.get_type() == Variant::CALLABLE) {
			return p_a.size() == 1 && ((p_method == "bindv" && p_a[0].get_type() == Variant::ARRAY) || (p_method == "unbind" && p_a[0].get_type() == Variant::INT && int64_t(p_a[0]) > 0 && int64_t(p_a[0]) <= INT32_MAX));
		}
		if (p_on.get_type() != Variant::OBJECT) {
			return false;
		}
		Object *o = p_on;
		if (Object::cast_to<MissingNode>(o)) {
			return (p_method == "add_child" && p_a.size() == 1 && Object::cast_to<MissingNode>(p_a[0])) || (p_method == "add_to_group" && p_a.size() == 2) || (p_method == "set_editable_instance" && p_a.size() == 2 && is_node(p_a[0]) && p_a[1].get_type() == Variant::BOOL);
		}
		return false;
	}

	Place &add(Node *p_node, Place::Kind p_kind) {
		Place &place = places[p_node];
		place.kind = p_kind;
		return place;
	}
	static MissingNode *stand_in(const String &p_class) {
		MissingNode *node = memnew(MissingNode);
		node->set_original_class(p_class);
		node->set_recording_properties(true);
		return node;
	}
	// The node at a path. One that another scene brings is made when it is first asked for.
	Node *reach(Node *p_from, const NodePath &p_path) {
		if (p_path.is_empty() || p_path.is_absolute() || p_path.get_subname_count()) {
			return nullptr;
		}
		Node *at_node = p_from;
		for (const StringName &name : p_path.get_names()) {
			Node *next = at_node->get_node_or_null(NodePath(Vector<StringName>({ name }), false));
			if (!next && places[at_node].open() && name != StringName("..") && String(name).validate_node_name() == String(name)) {
				next = stand_in(String());
				next->set_name(name);
				add(next, Place::INSIDE);
				at_node->add_child(next);
			}
			if (!next) {
				return nullptr;
			}
			at_node = next;
		}
		return at_node;
	}
	bool connect(Node *p_from, const LocalVector<Variant> &p_a) {
		if (p_a.size() != 3 || !p_a[0].is_string() || String(p_a[0]).is_empty() || p_a[1].get_type() != Variant::CALLABLE || p_a[2].get_type() != Variant::INT) {
			return false;
		}
		Link link;
		link.from = p_from;
		link.signal = p_a[0];
		link.flags = int64_t(p_a[2]) & ~Object::CONNECT_INHERITED;
		Callable callable = p_a[1];
		if (callable.is_custom()) {
			if (CallableCustomUnbind *unbind = dynamic_cast<CallableCustomUnbind *>(callable.get_custom())) {
				link.unbinds = unbind->get_unbinds();
				callable = Callable(unbind->get_callable());
			}
		}
		if (callable.is_custom()) {
			if (CallableCustomBind *bind = dynamic_cast<CallableCustomBind *>(callable.get_custom())) {
				link.binds = bind->get_binds();
				callable = Callable(bind->get_callable());
			}
		}
		link.to = Object::cast_to<Node>(callable.get_object());
		link.method = callable.get_method();
		if (callable.is_custom() || !link.to || link.flags < 0 || link.flags >= Object::CONNECT_INHERITED) {
			return false; // A scene has one list of bound values, and drops arguments after it.
		}
		if (link.flags & Object::CONNECT_PERSIST) {
			links.push_back(link);
		}
		return true;
	}
	// Calls that need the other scene, or that say what a stand-in cannot keep. Returns whether it is one of them.
	bool special(Object *p_o, const String &p_method, const LocalVector<Variant> &p_a, Variant &r_out) {
		const auto check = [&](bool p_right) { if (!p_right) { fail(("refused call " + p_method).utf8().get_data()); } };
		const auto has = [&](std::initializer_list<Variant::Type> p_types) {
			check(p_a.size() == p_types.size());
			for (uint32_t i = 0; i < p_a.size(); i++) {
				check(p_a[i].get_type() == p_types.begin()[i]);
			}
		};
		if (Resource *resource = Object::cast_to<Resource>(p_o)) {
			PackedScene *scene = Object::cast_to<PackedScene>(resource);
			if (p_method == "pack") {
				check(scene && scene->is_built_in() && p_a.size() == 1 && is_node(p_a[0]));
				pack(scene, Object::cast_to<Node>((Object *)p_a[0]));
				r_out = OK;
				return true;
			}
			if (p_method == "instantiate") {
				has({ Variant::INT });
				const int64_t state = p_a[0];
				check((scene || !resource->is_built_in()) && (state == PackedScene::GEN_EDIT_STATE_INSTANCE || state == PackedScene::GEN_EDIT_STATE_MAIN_INHERITED));
				Node *node = stand_in(String());
				add(node, state == PackedScene::GEN_EDIT_STATE_INSTANCE ? Place::INSTANCE : Place::INHERITED).scene = Ref<Resource>(resource);
				r_out = node;
				return true;
			}
			return false;
		}
		Node *node = Object::cast_to<Node>(p_o);
		if (!node) {
			return false;
		}
		if (p_method == "get_node") {
			check(p_a.size() >= 1 && p_a.size() <= 3 && p_a[0].get_type() == Variant::NODE_PATH && (p_a.size() < 2 || p_a[1].get_type() == Variant::PACKED_INT32_ARRAY) && (p_a.size() < 3 || p_a[2].get_type() == Variant::INT));
			Node *found = reach(node, p_a[0]);
			check(found);
			Place &place = places[found];
			if (place.kind == Place::INSIDE) {
				if (p_a.size() > 1) {
					place.ids = p_a[1];
				}
				if (p_a.size() > 2) {
					place.index = p_a[2];
				}
			}
			r_out = found;
			return true;
		}
		if (p_method == "connect") {
			check(connect(node, p_a));
			r_out = OK;
			return true;
		}
		if (p_method == "move_child") {
			has({ Variant::OBJECT, Variant::INT });
			Node *child = is_node(p_a[0]) ? Object::cast_to<Node>((Object *)p_a[0]) : nullptr;
			const int64_t index = p_a[1];
			check(child && child->get_parent() == node && index >= 0 && index <= INT32_MAX);
			if (!places[node].open()) {
				check(index < node->get_child_count());
				node->move_child(child, index);
				places[child].index = index;
				return true;
			}
			// The other scene may have more children than the guest knows, so Godot does this when it loads the scene.
			check(places[child].kind != Place::INSIDE);
			node->move_child(child, node->get_child_count() - 1);
			places[child].index = index;
			return true;
		}
		if (p_method == "set_unique_scene_id") {
			has({ Variant::INT });
			const int64_t id = p_a[0];
			check(places[node].kind != Place::INSIDE && id > 0 && id <= INT32_MAX);
			node->set_unique_scene_id(id);
			return true;
		}
		if (p_method == "set_scene_instance_load_placeholder") {
			has({ Variant::BOOL });
			check(places[node].kind == Place::INSTANCE && !places[node].scene->is_built_in());
			node->set_scene_instance_load_placeholder(p_a[0]);
			return true;
		}
		if (p_method == "set_editable_instance") {
			check(allowed(p_o, p_method, p_a) && places[(Object *)p_a[0]].open());
		}
		return false;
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
		Variant out;
		if (registers[on].get_type() == Variant::OBJECT && special(registers[on], method, values, out)) {
			return out;
		}
		if (!allowed(registers[on], method, values)) {
			fail(("refused call " + method).utf8().get_data());
		}
		Callable::CallError error;
		registers[on].callp(method, pointers.ptr(), n, out, error);
		if (error.error != Callable::CallError::CALL_OK) {
			fail(("refused call " + method).utf8().get_data());
		}
		return out;
	}
	Variant create(uint32_t p_kind, const String &p_type) {
		if (p_kind == 0) {
			Node *node = stand_in(p_type);
			add(node, Place::MADE);
			return node;
		}
		return OtherFiles::make(p_type);
	}
	void set(Object *p_o, const String &p_name, const Variant &p_v) {
		if (p_name == "_bundled") {
			// Godot trusts the numbers in it.
			if (!Object::cast_to<PackedScene>(p_o) || !Object::cast_to<PackedScene>(p_o)->is_built_in() || p_v.get_type() != Variant::DICTIONARY || !GDScript::SceneCheck::whole(p_v)) {
				fail("refused property");
			}
			tables.insert(p_o);
		}
		Place *place = places.getptr(p_o);
		if (place && place->kind == Place::INSIDE && p_name == "name") {
			fail("refused property"); // It has the name that the other scene gives it.
		}
		bool ok = false;
		p_o->set(p_name, p_v, &ok);
		if (!ok) {
			fail("refused property");
		}
		if (!place) {
			return;
		}
		if (p_name == "name") {
			place->named = true;
		} else if (Place::saves(p_name) && !place->properties.has(p_name)) {
			place->properties.push_back(p_name);
		}
	}

public:
	CallsToScene(const Bytes &p_bytes, const ProfileCheck &p_check) :
			bytes(p_bytes), check(p_check) {}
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
					set(o, name, reg());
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
		if (scene.is_null() || (scene->get_state()->get_node_count() == 0 && !tables.has(scene.ptr()))) {
			fail("register 0 holds no scene");
		}
		check_values();
		return scene;
	}
};
