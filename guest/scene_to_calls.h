#pragma once

// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-License-Identifier: MIT
// The inverse of the call list player: reads a .scn with Godot's own loader and writes the calls that build it again.
// What Godot's own calls cannot make, such as a node whose parent is gone, is given as the scene's whole table of nodes.
#include "godot_core.h"
#include "nodes.h"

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
	uint32_t call(uint32_t p_on, const char *p_method, std::initializer_list<uint32_t> p_arguments) {
		count++;
		u32(1);
		u32(registers++);
		u32(p_on);
		text(p_method);
		u32(p_arguments.size());
		for (const uint32_t a : p_arguments) {
			u32(a);
		}
		return registers - 1;
	}
	uint32_t make(const char *p_what, std::initializer_list<uint32_t> p_arguments) { return call(UINT32_MAX, p_what, p_arguments); }
	void set_to(uint32_t p_on, const String &p_name, uint32_t p_r) {
		count++;
		u32(46);
		u32(p_on);
		text(p_name);
		u32(p_r);
	}
	void set(uint32_t p_on, const String &p_name, const Variant &p_v) { set_to(p_on, p_name, value(p_v)); }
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
		Resource *resource = Object::cast_to<Resource>(p_o);
		if (!resource) {
			refuse("it holds a " + p_o->get_class());
		}
		uint32_t r = 0;
		if (!resource->is_built_in()) {
			const String path = resource->get_path();
			const uint32_t from = constant(path), type = constant(resource->get_save_class());
			const ResourceUID::ID uid = OtherFiles::uid(path, false);
			r = uid == ResourceUID::INVALID_ID ? make("load", { from, type }) : make("load", { from, type, constant(uid) });
		} else if (PackedScene *scene = Object::cast_to<PackedScene>(resource)) {
			r = registers++;
			write_scene(scene, r);
		} else {
			r = create(1, resource->get_save_class(), registers++);
			stored(resource, r);
		}
		return known[p_o] = r;
	}
	// The same choice the binary saver makes: stored properties that differ from the class default.
	void stored(Object *p_o, uint32_t p_r) {
		List<PropertyInfo> list;
		p_o->get_property_list(&list);
		for (const PropertyInfo &p : list) {
			if (!(p.usage & PROPERTY_USAGE_STORAGE) || p.name == "_bundled" || p.name == "resource_path" || p.name == META_PROPERTY_MISSING_RESOURCES) {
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
		// Godot keeps a stand-in that it read for a real resource here.
		const Dictionary others = p_o->get_meta(META_MISSING_RESOURCES, Dictionary());
		for (const KeyValue<Variant, Variant> &x : others) {
			set(p_r, x.key, x.value);
		}
	}

	struct Row { // A node of the table.
		int parent = -1, owner = -1, type = 0, index = -1, instance = -1;
		int32_t id = 0;
		String name;
		LocalVector<Pair<int, int>> properties;
		LocalVector<int> groups;
		// What it comes to.
		Place::Kind kind = Place::MADE;
		String path; // From the root, whose own path is empty.
		uint32_t r = 0;
	};
	struct Table {
		Vector<String> names;
		Array values, paths, editable, id_paths;
		Vector<int> conns;
		LocalVector<Row> rows;
		HashMap<String, Place::Kind> known; // The nodes so far.
		HashMap<String, PackedInt32Array> ids;
		int base = -1, links = 0;

		explicit Table(const Dictionary &p_d) :
				names(p_d["names"]), values(p_d["variants"]), paths(p_d["node_paths"]), editable(p_d["editable_instances"]), id_paths(p_d["id_paths"]), conns(p_d["conns"]), base(p_d.get("base_scene", -1)), links(p_d["conn_count"]) {
			const Vector<int> all = p_d["nodes"], unique = p_d["node_ids"];
			const int *at = all.ptr();
			rows.resize(int(p_d["node_count"]));
			for (uint32_t i = 0; i < rows.size(); i++) {
				Row &row = rows[i];
				row.parent = at[0];
				row.owner = at[1];
				row.type = at[2];
				row.name = names[at[3] & GDScript::SceneCheck::NAME];
				row.index = int(uint32_t(at[3]) >> 18) - 1;
				row.instance = at[4];
				row.id = i < uint32_t(unique.size()) ? unique[i] : 0;
				int n = at[5];
				for (at += 6; n; n--, at += 2) {
					row.properties.push_back({ at[0], at[1] });
				}
				for (n = *at++; n; n--) {
					row.groups.push_back(*at++);
				}
			}
			for (int i = 0; i < MIN(paths.size(), id_paths.size()); i++) {
				String path;
				const PackedInt32Array way = id_paths[i];
				if (way.size() && follow(String(), paths[i], path) && !path.is_empty()) {
					ids[path] = way;
				}
			}
		}
		// Where a path leads from a node. False if the node cannot be named by a call.
		static bool follow(const String &p_from, const NodePath &p_path, String &r_to) {
			if (p_path.is_empty() || p_path.is_absolute() || p_path.get_subname_count()) {
				return false;
			}
			r_to = p_from;
			for (const StringName &part : p_path.get_names()) {
				const String name = part;
				if (name == "..") {
					if (r_to.is_empty()) {
						return false;
					}
					r_to = r_to.contains_char('/') ? r_to.get_base_dir() : String();
				} else if (name != ".") {
					if (!is_name(name)) {
						return false;
					}
					r_to = below(r_to, name);
				}
			}
			return true;
		}
		static bool is_name(const String &p_name) { return !p_name.is_empty() && p_name != "." && p_name != ".." && p_name.validate_node_name() == p_name; }
		static String below(const String &p_path, const String &p_name) { return p_path.is_empty() ? p_name : p_path + "/" + p_name; }
		// Whether there is a node, or another scene that can bring one.
		bool reach(const String &p_path) {
			if (known.has(p_path)) {
				return true;
			}
			String above = p_path;
			while (!known.has(above)) {
				above = above.contains_char('/') ? above.get_base_dir() : String();
			}
			if (known[above] == Place::MADE) {
				return false;
			}
			for (String path = p_path; path != above; path = path.contains_char('/') ? path.get_base_dir() : String()) {
				known[path] = Place::INSIDE;
			}
			return true;
		}
		bool reach_id(int p_id, String &r_path) {
			if (p_id & SceneState::FLAG_ID_IS_PATH) {
				return follow(String(), paths[p_id & SceneState::FLAG_MASK], r_path) && reach(r_path);
			}
			r_path = rows[p_id].path;
			return true;
		}
		bool reach_export(const String &p_from, const Variant &p_v) {
			String to;
			return p_v.get_type() == Variant::NODE_PATH && follow(p_from, p_v, to) && reach(to);
		}
		bool is_other_scene(const Variant &p_v) const {
			const Ref<Resource> resource = p_v;
			return resource.is_valid() && (!resource->is_built_in() || Object::cast_to<PackedScene>(resource.ptr()));
		}
		// Whether a node takes the property, and gives it back unchanged.
		static bool takes(const String &p_name, const Variant &p_v) {
			if (p_name.is_empty() || !Place::saves(p_name)) {
				return false;
			}
			if (p_name == "script") {
				return p_v.get_type() == Variant::NIL || Object::cast_to<Script>(p_v.get_validated_object());
			}
			if (!p_name.begins_with("metadata/") && !MissingNode::get_gdtype_static().members().has(p_name)) {
				return true;
			}
			static MissingNode *node = memnew(MissingNode);
			const int before = GodotErrors::count;
			Reading::strict = false;
			bool ok = false;
			node->set(p_name, p_v, &ok);
			ok = ok && GodotErrors::count == before && node->get(p_name).get_type() == p_v.get_type() && node->get(p_name) == p_v;
			Reading::strict = true;
			GodotErrors::count = before;
			return ok;
		}
		static bool is_new(HashSet<String> &r_seen, const String &p_name) {
			const bool is = !r_seen.has(p_name);
			r_seen.insert(p_name);
			return is;
		}
		// Whether calls can make all of it. Then every row has its kind and its path.
		bool has_calls() {
			if (rows.is_empty()) {
				return false;
			}
			HashMap<String, int> children;
			for (uint32_t i = 0; i < rows.size(); i++) {
				Row &row = rows[i];
				const bool brought = row.type == SceneState::TYPE_INSTANTIATED;
				if (!is_name(row.name) || (!brought && names[row.type].is_empty())) {
					return false;
				}
				if (i == 0) {
					row.kind = base >= 0 ? Place::INHERITED : Place::MADE;
					if (row.parent != -1 || row.owner != -1 || row.instance >= 0 || row.index != -1 || brought != (base >= 0) || (base >= 0 && !is_other_scene(values[base]))) {
						return false;
					}
				} else {
					row.kind = row.instance >= 0 ? Place::INSTANCE : brought ? Place::INSIDE
																			 : Place::MADE;
					String parent;
					if (row.parent < 0 || !reach_id(row.parent, parent) || (row.kind == Place::INSTANCE && !brought) || (row.kind == Place::INSIDE ? row.owner != 0 && row.owner != -1 : row.owner != 0)) {
						return false;
					}
					row.path = below(parent, row.name);
					if (known[parent] == Place::MADE && row.index > children[parent]++) {
						return false;
					}
					if (row.kind == Place::INSIDE ? !reach(row.path) || known[row.path] != Place::INSIDE : known.has(row.path)) {
						return false;
					}
					if (row.kind == Place::INSTANCE) {
						const Variant other = values[row.instance & SceneState::FLAG_MASK];
						const bool placeholder = row.instance & SceneState::FLAG_INSTANCE_IS_PLACEHOLDER;
						if (placeholder ? other.get_type() != Variant::STRING || !String(other).is_resource_file() || OtherFiles::place(other) != String(other) : !is_other_scene(other)) {
							return false;
						}
					}
				}
				known[row.path] = row.kind;
				HashSet<String> seen;
				for (const int group : row.groups) {
					if (names[group].is_empty() || !is_new(seen, names[group])) {
						return false;
					}
				}
				seen.clear();
				for (const Pair<int, int> &property : row.properties) {
					const String name = names[property.first & SceneState::FLAG_PROP_NAME_MASK];
					if (!is_new(seen, name) || !takes(name, property.first & SceneState::FLAG_PATH_PROPERTY_IS_NODE ? Variant() : values[property.second])) {
						return false;
					}
				}
			}
			for (const Row &row : rows) { // The nodes can come later than the property.
				for (const Pair<int, int> &property : row.properties) {
					if (!(property.first & SceneState::FLAG_PATH_PROPERTY_IS_NODE)) {
						continue;
					}
					const Variant v = values[property.second];
					if (v.get_type() == Variant::ARRAY) {
						for (const Variant &x : Array(v)) {
							if (x.get_type() != Variant::NIL && !reach_export(row.path, x)) {
								return false;
							}
						}
					} else if (v.get_type() == Variant::DICTIONARY) {
						for (const KeyValue<Variant, Variant> &x : Dictionary(v)) {
							reach_export(row.path, x.key); // Which of them are nodes, the scene does not say.
							reach_export(row.path, x.value);
						}
					} else if (!reach_export(row.path, v)) {
						return false;
					}
				}
			}
			HashSet<String> seen;
			const int *at = conns.ptr();
			for (int i = 0; i < links; i++, at += 7 + at[5]) {
				String from, to;
				if (!reach_id(at[0], from) || !reach_id(at[1], to) || names[at[2]].is_empty() || names[at[3]].is_empty() || at[4] < 0 || at[4] >= Object::CONNECT_INHERITED || at[6 + at[5]] < 0 || !is_new(seen, from + ":" + names[at[2]] + ":" + to + ":" + names[at[3]])) {
					return false;
				}
			}
			for (const Variant &x : editable) {
				String path;
				if (x.get_type() != Variant::NODE_PATH || !follow(String(), x, path) || path.is_empty() || !reach(path) || known[path] == Place::MADE) {
					return false;
				}
			}
			return true;
		}
		// Whether the player would give the nodes the same numbers.
		bool has_usual_ids() const {
			int32_t next = 0;
			String before;
			for (const Row &row : rows) {
				const String above = row.path.contains_char('/') ? row.path.get_base_dir() : String();
				if (!above.is_empty() && above != before && !before.begins_with(above + "/")) {
					return false; // It counts them in the order of the tree.
				}
				before = row.path;
				if (row.kind != Place::INSIDE && row.id != ++next) {
					return false;
				}
			}
			return true;
		}
	};

	uint32_t node_at(const Table &p_table, HashMap<String, uint32_t> &r_nodes, const String &p_path) {
		if (const uint32_t *r = r_nodes.getptr(p_path)) {
			return *r;
		}
		const uint32_t path = constant(NodePath(p_path));
		const PackedInt32Array *ids = p_table.ids.getptr(p_path);
		return r_nodes[p_path] = ids ? call(r_nodes[String()], "get_node", { path, constant(*ids) }) : call(r_nodes[String()], "get_node", { path });
	}
	uint32_t exported(Table &p_table, HashMap<String, uint32_t> &r_nodes, const String &p_from, const Variant &p_v) {
		const auto item = [&](const Variant &p_x) {
			String to;
			return p_table.reach_export(p_from, p_x) && Table::follow(p_from, p_x, to) ? node_at(p_table, r_nodes, to) : value(p_x);
		};
		if (p_v.get_type() == Variant::ARRAY) {
			const uint32_t empty = constant(Array()), type = constant(Variant::OBJECT), name = constant("Node"), none = constant(Variant());
			const uint32_t r = make("Array", { empty, type, name, none });
			for (const Variant &x : Array(p_v)) {
				const uint32_t one = item(x);
				call(r, "push_back", { one });
			}
			return r;
		}
		if (p_v.get_type() == Variant::DICTIONARY) {
			const Dictionary d = p_v;
			bool any = false;
			for (const KeyValue<Variant, Variant> &x : d) {
				any = any || p_table.reach_export(p_from, x.key) || p_table.reach_export(p_from, x.value);
			}
			uint32_t r = constant(Dictionary());
			if (!any) {
				const uint32_t all = constant(Variant::NIL), no_name = constant(""), none = constant(Variant()), type = constant(Variant::OBJECT), name = constant("Node");
				r = make("Dictionary", { r, all, no_name, none, type, name, none });
			}
			for (const KeyValue<Variant, Variant> &x : d) {
				const uint32_t k = item(x.key), one = item(x.value);
				call(r, "set", { k, one });
			}
			return r;
		}
		return item(p_v);
	}

	void write_scene(PackedScene *p_scene, uint32_t p_r) {
		const Dictionary bundled = p_scene->get_state()->get_bundled_scene();
		Table table(bundled);
		if (!table.has_calls()) {
			create(1, "PackedScene", p_r);
			stored(p_scene, p_r);
			set(p_r, "_bundled", bundled);
			return;
		}
		const Array &values = table.values;
		const auto name_of = [&](const Pair<int, int> &p_property) { return table.names[p_property.first & SceneState::FLAG_PROP_NAME_MASK]; };
		const auto is_export = [](const Pair<int, int> &p_property) { return bool(p_property.first & SceneState::FLAG_PATH_PROPERTY_IS_NODE); };
		HashMap<String, uint32_t> nodes;
		LocalVector<uint32_t> late; // For each row, the first property that waits for all nodes.
		const bool usual_ids = table.has_usual_ids();
		for (Row &row : table.rows) {
			const String above = row.path.contains_char('/') ? row.path.get_base_dir() : String();
			if (table.ids.has(above)) {
				node_at(table, nodes, above); // The player would make it without them.
			}
			switch (row.kind) {
				case Place::MADE:
					row.r = create(0, table.names[row.type], registers++);
					break;
				case Place::INSIDE: {
					const PackedInt32Array *ids = table.ids.getptr(row.path);
					const uint32_t path = constant(NodePath(row.path)), way = constant(ids ? *ids : row.id ? PackedInt32Array({ row.id })
																										   : PackedInt32Array());
					row.r = row.index < 0 ? call(nodes[String()], "get_node", { path, way }) : call(nodes[String()], "get_node", { path, way, constant(row.index) });
				} break;
				default: {
					Variant other = values[row.kind == Place::INHERITED ? table.base : row.instance & SceneState::FLAG_MASK];
					const bool placeholder = row.kind == Place::INSTANCE && row.instance & SceneState::FLAG_INSTANCE_IS_PLACEHOLDER;
					if (placeholder) {
						other = ResourceLoader::load(other, "PackedScene");
					}
					const uint32_t from = value(other), state = constant(row.kind == Place::INHERITED ? PackedScene::GEN_EDIT_STATE_MAIN_INHERITED : PackedScene::GEN_EDIT_STATE_INSTANCE);
					row.r = call(from, "instantiate", { state });
					if (placeholder) {
						call(row.r, "set_scene_instance_load_placeholder", { constant(true) });
					}
				}
			}
			const uint32_t r = row.r;
			nodes[row.path] = r;
			if (row.kind != Place::INSIDE) {
				set(r, "name", row.name);
			}
			uint32_t next = 0;
			for (; next < row.properties.size() && !is_export(row.properties[next]); next++) {
				set(r, name_of(row.properties[next]), values[row.properties[next].second]);
			}
			late.push_back(next);
			for (const int group : row.groups) {
				const uint32_t g = constant(StringName(table.names[group])), keep = constant(true);
				call(r, "add_to_group", { g, keep });
			}
			if (!usual_ids && row.kind != Place::INSIDE && row.id > 0) {
				call(r, "set_unique_scene_id", { constant(row.id) });
			}
			if (row.path.is_empty()) {
				continue;
			}
			if (row.kind != Place::INSIDE) {
				const uint32_t parent = node_at(table, nodes, above);
				call(parent, "add_child", { r });
				if (row.index >= 0) {
					call(parent, "move_child", { r, constant(row.index) });
				}
			}
			if (row.owner == 0) {
				set_to(r, "owner", nodes[String()]);
			}
		}
		for (uint32_t i = 0; i < table.rows.size(); i++) {
			const Row &row = table.rows[i];
			for (uint32_t k = late[i]; k < row.properties.size(); k++) {
				const Variant &v = values[row.properties[k].second];
				set_to(row.r, name_of(row.properties[k]), is_export(row.properties[k]) ? exported(table, nodes, row.path, v) : value(v));
			}
		}
		for (const Variant &x : table.editable) {
			String path;
			Table::follow(String(), x, path);
			const uint32_t node = node_at(table, nodes, path), yes = constant(true);
			call(nodes[String()], "set_editable_instance", { node, yes });
		}
		const int *at = table.conns.ptr();
		for (int i = 0; i < table.links; i++, at += 7 + at[5]) {
			String from_path, to_path;
			table.reach_id(at[0], from_path);
			table.reach_id(at[1], to_path);
			const uint32_t from = node_at(table, nodes, from_path), to = node_at(table, nodes, to_path), method = constant(StringName(table.names[at[3]]));
			uint32_t callable = make("Callable", { to, method });
			if (at[5]) {
				Array binds;
				for (int k = 0; k < at[5]; k++) {
					binds.push_back(values[at[6 + k]]);
				}
				callable = call(callable, "bindv", { value(binds) });
			}
			if (at[6 + at[5]]) {
				callable = call(callable, "unbind", { constant(at[6 + at[5]]) });
			}
			const uint32_t signal = constant(StringName(table.names[at[2]])), flags = constant(at[4] | Object::CONNECT_PERSIST);
			call(from, "connect", { signal, callable, flags });
		}
		create(1, "PackedScene", p_r);
		stored(p_scene, p_r);
		call(p_r, "pack", { nodes[String()] });
	}

public:
	Bytes &write(const Ref<PackedScene> &p_scene) {
		for (const uint32_t v : { 0x50415447u, 1u, 0u, 0u }) {
			u32(v);
		}
		write_scene(*p_scene, 0);
		memcpy(out.ptr() + 8, &count, 4);
		memcpy(out.ptr() + 12, &registers, 4);
		return out;
	}
};
