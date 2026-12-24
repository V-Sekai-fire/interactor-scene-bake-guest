#pragma once

// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-License-Identifier: MIT
// Generated scenes: what is asked for, the calls that ask for it, and a check that a scene holds it.
#include "support.h"

struct Value { // A plain value, a shared resource, or a container of values.
	enum Kind { PLAIN,
		RESOURCE,
		ARRAY,
		DICTIONARY } kind = PLAIN;
	Variant plain;
	int resource = 0;
	std::vector<Value> items; // For a dictionary: key, value, key, value.
};
struct Property {
	std::string name;
	Value value;
};
struct Model;
struct Thing {
	std::string type;
	std::vector<Property> properties;
	std::string file; // Another file, which has no properties here.
	std::shared_ptr<Model> scene; // Of a PackedScene that is in no other file.
};
inline int64_t uid(const std::string &p_file) {
	return p_file.size() * 77;
} // Two files can have the same one.
struct Export { // Exported nodes: one, or a list with a null at its end.
	std::string name;
	enum Shape { ONE,
		LIST,
		TABLE } shape = ONE;
	std::vector<int> targets;
};
struct Spot {
	Thing thing;
	std::string name;
	int parent = -1;
	std::vector<std::string> groups;
	bool script = false;
	enum { MADE,
		INSTANCE,
		LATER, // A placeholder.
		INSIDE,
		INHERITED } kind = MADE;
	int scene = 0; // The resource it is an instance of.
	bool editable = false;
	int index = -1; // Among the children of a node that comes from another scene.
	int id = 0;
	std::vector<Export> exports;
	bool open() const { return kind != MADE; }
	bool saved() const { return kind != INSIDE || thing.properties.size() || groups.size() || exports.size() || script; }
};
struct Connection {
	int from, to, flags, unbinds;
	std::vector<Value> binds;
};
struct Model {
	std::vector<Thing> resources;
	std::vector<Spot> nodes;
	std::vector<Connection> connections;
	std::string path(int p_node) const { // As SceneState gives it.
		const Spot &p = nodes[p_node];
		return p.parent < 0 ? "." : p.parent == 0 ? p.name
												  : path(p.parent) + "/" + p.name;
	}
	std::string way(int p_from, int p_to) const { // As Node.get_path_to gives it.
		std::vector<int> up, down;
		for (int i = p_from; i >= 0; i = nodes[i].parent) {
			up.push_back(i);
		}
		for (int i = p_to; i >= 0; i = nodes[i].parent) {
			down.push_back(i);
		}
		while (up.size() && down.size() && up.back() == down.back()) {
			up.pop_back();
			down.pop_back();
		}
		std::string way;
		for (size_t i = 0; i < up.size(); i++) {
			way += way.empty() ? ".." : "/..";
		}
		for (size_t i = down.size(); i-- > 0;) {
			way += (way.empty() ? "" : "/") + nodes[down[i]].name;
		}
		return way.empty() ? "." : way;
	}
};

inline Variant plain(witness::RNG &p_g) {
	const int n = p_g.int_range(0, 5);
	switch (p_g.int_range(0, 17)) {
		case 0:
			return Variant();
		case 1:
			return p_g.int_range(0, 1) == 1;
		case 2:
			return p_g.int64_range(INT64_MIN, INT64_MAX);
		case 3:
			return p_g.float_range(-1e6, 1e6);
		case 4:
			return String::utf8("words ") + itos(p_g.int_range(0, 99));
		case 5:
			return Vector2(p_g.int_range(-9, 9), .5f);
		case 6:
			return Vector3(p_g.int_range(-9, 9), .25f, -1);
		case 7:
			return Quaternion(0, 0, 0, 1);
		case 8:
			return Color(.5f, .25f, 1, .125f);
		case 9:
			return Transform3D(Basis(), Vector3(p_g.int_range(-9, 9), 2, 3));
		case 10:
			return StringName("name" + itos(n));
		case 11:
			return NodePath("A/B:position:x");
		case 12: {
			PackedByteArray a;
			for (int i = 0; i < n * 3; i++) {
				a.push_back(p_g.int_range(0, 255));
			}
			return a;
		}
		case 13: {
			PackedInt32Array a;
			for (int i = 0; i < n; i++) {
				a.push_back(p_g.int_range(-9999, 9999));
			}
			return a;
		}
		case 14: {
			PackedFloat32Array a;
			for (int i = 0; i < n * 50; i++) {
				a.push_back(i * .5f);
			}
			return a;
		}
		case 15: {
			PackedStringArray a;
			for (int i = 0; i < n; i++) {
				a.push_back("s" + itos(i));
			}
			return a;
		}
		case 16: {
			PackedVector3Array a;
			for (int i = 0; i < n; i++) {
				a.push_back(Vector3(i, 1, 2));
			}
			return a;
		}
		default:
			return Vector4(1, 2, 3, p_g.int_range(-9, 9));
	}
}
inline Value value(witness::RNG &p_g, int p_resources, int p_depth = 0) {
	Value v;
	const int kind = p_g.int_range(0, 9);
	if (kind < 2 && p_resources) {
		v.kind = Value::RESOURCE;
		v.resource = p_g.int_range(0, p_resources - 1);
	} else if (kind < 5 && p_depth < 3) {
		v.kind = kind == 2 ? Value::DICTIONARY : Value::ARRAY;
		for (int i = p_g.int_range(0, 3); i > 0; i--) {
			if (v.kind == Value::DICTIONARY) {
				Value key;
				key.plain = "key" + itos(i);
				v.items.push_back(key);
			}
			v.items.push_back(value(p_g, p_resources, p_depth + 1));
		}
	} else {
		v.plain = plain(p_g);
	}
	return v;
}
inline Thing thing(witness::RNG &p_g, const std::string &p_type, int p_resources) {
	Thing t{ p_type, {}, "", nullptr };
	for (int i = p_g.int_range(0, 4); i > 0; i--) {
		t.properties.push_back({ (p_g.int_range(0, 1) ? "tracks/" : "p") + std::to_string(i), value(p_g, p_resources) });
	}
	return t;
}
inline Model model(witness::RNG &p_g, const witness::Level &p_level);
inline Model model_in(witness::RNG &p_g, const witness::Level &p_level, int p_depth) {
	witness::Level small = p_level;
	small.fin_bound = 3;
	Model m;
	std::vector<int> scenes;
	for (int i = p_g.int_range(0, p_level.fin_bound); i > 0; i--) {
		const int kind = p_g.int_range(0, 9);
		if (kind == 0 && p_depth < 3) {
			scenes.push_back(m.resources.size());
			m.resources.push_back({ "PackedScene", {}, "", std::make_shared<Model>(model_in(p_g, small, p_depth + 1)) });
			continue;
		}
		if (kind < 3) {
			const bool scene = kind == 1;
			if (scene) {
				scenes.push_back(m.resources.size());
			}
			m.resources.push_back({ scene ? "PackedScene" : "Texture2D", {}, "res://other" + std::to_string(p_depth) + "_" + std::to_string(i) + (scene ? ".tscn" : ".png"), nullptr });
			continue;
		}
		m.resources.push_back(thing(p_g, "Kind" + std::to_string(p_g.int_range(0, 3)), m.resources.size()));
	}
	const bool numbered = p_g.int_range(0, 3) == 0;
	for (int i = 0, n = p_g.int_range(1, p_level.fin_bound); i < n; i++) {
		Spot p{ thing(p_g, "Type" + std::to_string(p_g.int_range(0, 3)), m.resources.size()), "N" + std::to_string(i), i ? p_g.int_range(0, i - 1) : -1, {}, p_g.int_range(0, 4) == 0 };
		for (int k = p_g.int_range(0, 2); k > 0; k--) {
			p.groups.push_back("group" + std::to_string(k));
		}
		if (scenes.size() && p_g.int_range(0, 2) == 0) {
			p.scene = scenes[p_g.int_range(0, scenes.size() - 1)];
			p.kind = i == 0 ? Spot::INHERITED : p_g.int_range(0, 4) == 0 && m.resources[p.scene].file.size() ? Spot::LATER
																											 : Spot::INSTANCE;
			p.editable = p.kind == Spot::INSTANCE && p_g.int_range(0, 1);
		} else if (i && m.nodes[p.parent].open() && p_g.int_range(0, 1)) {
			p.kind = Spot::INSIDE;
		}
		if (i && p.kind != Spot::INSIDE && m.nodes[p.parent].open() && p_g.int_range(0, 1)) {
			p.index = p_g.int_range(0, 5);
		}
		if (i && !m.nodes[p.parent].open() && p_g.int_range(0, 5) == 0) {
			p.index = 0;
			for (const Spot &other : m.nodes) {
				p.index += other.parent == p.parent;
			}
		}
		if (numbered && p.kind != Spot::INSIDE) {
			p.id = 1000 - i * 7;
		}
		m.nodes.push_back(p);
	}
	const int last = m.nodes.size() - 1;
	for (int i = p_g.int_range(0, 3); i > 0; i--) {
		Export e{ "node" + std::to_string(i), Export::Shape(p_g.int_range(0, 2)), {} };
		for (int k = e.shape == Export::ONE ? 1 : p_g.int_range(0, 3); k > 0; k--) {
			e.targets.push_back(p_g.int_range(0, last));
		}
		m.nodes[p_g.int_range(0, last)].exports.push_back(e);
	}
	for (int i = p_g.int_range(0, 3); i > 0; i--) {
		Connection c{ p_g.int_range(0, last), p_g.int_range(0, last), p_g.int_range(0, 15) * 2 % 32 | 2 | p_g.int_range(0, 1), p_g.int_range(0, 2), {} };
		for (int k = p_g.int_range(0, 2); k > 0; k--) {
			c.binds.push_back(value(p_g, m.resources.size()));
		}
		m.connections.push_back(c);
	}
	return m;
}
inline Model model(witness::RNG &p_g, const witness::Level &p_level) {
	return model_in(p_g, p_level, 0);
}
inline std::vector<Model> smaller(const Model &p_m) {
	std::vector<Model> out;
	for (size_t i = 0; i < p_m.connections.size(); i++) {
		Model s = p_m;
		s.connections.erase(s.connections.begin() + i);
		out.push_back(s);
	}
	bool named = p_m.connections.size();
	for (size_t i = 0; i < p_m.nodes.size(); i++) {
		if (p_m.nodes[i].exports.size()) {
			Model s = p_m;
			s.nodes[i].exports.clear();
			out.push_back(s);
			named = true;
		}
	}
	if (p_m.nodes.size() > 1 && !named) { // Nothing names the last node by its number.
		Model s = p_m;
		s.nodes.pop_back();
		out.push_back(s);
	}
	for (size_t i = 0; i < p_m.nodes.size(); i++) {
		if (p_m.nodes[i].groups.size()) {
			Model s = p_m;
			s.nodes[i].groups.clear();
			out.push_back(s);
		}
		if (p_m.nodes[i].script) {
			Model s = p_m;
			s.nodes[i].script = false;
			out.push_back(s);
		}
		for (size_t k = 0; k < p_m.nodes[i].thing.properties.size(); k++) {
			Model s = p_m;
			s.nodes[i].thing.properties.erase(s.nodes[i].thing.properties.begin() + k);
			out.push_back(s);
		}
	}
	for (size_t i = 0; i < p_m.resources.size(); i++) {
		if (p_m.resources[i].properties.size()) {
			Model s = p_m;
			s.resources[i].properties.pop_back();
			out.push_back(s);
		}
	}
	return out;
}

inline uint32_t write(CallList &p_l, const Value &p_v, const std::vector<uint32_t> &p_resources) {
	if (p_v.kind == Value::RESOURCE) {
		return p_resources[p_v.resource];
	}
	if (p_v.kind == Value::PLAIN) {
		return p_l.value(p_v.plain);
	}
	const uint32_t r = p_l.value(p_v.kind == Value::ARRAY ? Variant(Array()) : Variant(Dictionary()));
	if (p_v.kind == Value::ARRAY) {
		for (const Value &x : p_v.items) {
			p_l.call(r, "push_back", { write(p_l, x, p_resources) });
		}
	} else {
		for (size_t i = 0; i < p_v.items.size(); i += 2) {
			const uint32_t k = write(p_l, p_v.items[i], p_resources), x = write(p_l, p_v.items[i + 1], p_resources);
			p_l.call(r, "set", { k, x });
		}
	}
	return r;
}
inline const char *SCRIPT = "extends Node\nvar p1 := 1\n";
inline uint32_t build(CallList &p_l, const Model &p_m, bool p_uids) { // The root.
	std::vector<uint32_t> resources, nodes;
	const auto fill = [&](uint32_t p_r, const Thing &p_t) { for (const Property &p : p_t.properties){ p_l.set(p_r, p.name, write(p_l, p.value, resources));
} };
	for (const Thing &t : p_m.resources) {
		if (t.file.size()) {
			resources.push_back(p_uids ? p_l.load(t.file, t.type, uid(t.file)) : p_l.load(t.file, t.type));
			continue;
		}
		if (t.scene) {
			resources.push_back(p_l.pack(build(p_l, *t.scene, p_uids)));
			continue;
		}
		const uint32_t r = p_l.create(1, t.type);
		fill(r, t);
		resources.push_back(r);
	}
	for (const Spot &p : p_m.nodes) {
		const uint32_t n = p.kind == Spot::MADE ? p_l.node(p.thing.type, p.name) : p.kind == Spot::INSIDE ? p_l.inside(nodes[p.parent], p.name)
																										  : p_l.instance(resources[p.scene], p.name, p.kind == Spot::INHERITED ? 3 : 1);
		fill(n, p.thing);
		if (p.script) {
			const uint32_t s = p_l.create(1, "GDScript");
			p_l.set(s, "script/source", p_l.value(SCRIPT));
			p_l.set(n, "script", s);
		}
		for (const std::string &g : p.groups) {
			p_l.call(n, "add_to_group", { p_l.value(StringName(g.c_str())), p_l.value(true) });
		}
		if (p.parent >= 0 && p.kind != Spot::INSIDE) {
			p_l.add(nodes[p.parent], n, nodes[0]);
		}
		nodes.push_back(n);
		if (p.id) {
			p_l.call(n, "set_unique_scene_id", { p_l.value(p.id) });
		}
		if (p.index >= 0) {
			p_l.call(nodes[p.parent], "move_child", { n, p_l.value(p.index) });
		}
		if (p.kind == Spot::LATER) {
			p_l.call(n, "set_scene_instance_load_placeholder", { p_l.value(true) });
		}
		if (p.editable) {
			p_l.call(nodes[0], "set_editable_instance", { n, p_l.value(true) });
		}
	}
	for (size_t i = 0; i < nodes.size(); i++) {
		for (const Export &e : p_m.nodes[i].exports) {
			if (e.shape == Export::ONE) {
				p_l.set(nodes[i], e.name, nodes[e.targets[0]]);
				continue;
			}
			const uint32_t null = p_l.value(Variant()), type = p_l.value(int(Variant::OBJECT)), name = p_l.value("Node"), any = p_l.value(0), no_name = p_l.value("");
			const uint32_t r = e.shape == Export::LIST ? p_l.call(UINT32_MAX, "Array", { p_l.value(Array()), type, name, null }) : p_l.call(UINT32_MAX, "Dictionary", { p_l.value(Dictionary()), any, no_name, null, type, name, null });
			for (size_t k = 0; k <= e.targets.size(); k++) {
				const uint32_t x = k < e.targets.size() ? nodes[e.targets[k]] : null;
				if (e.shape == Export::LIST) {
					p_l.call(r, "push_back", { x });
				} else {
					p_l.call(r, "set", { p_l.value(int(k)), x });
				}
			}
			p_l.set(nodes[i], e.name, r);
		}
	}
	for (size_t i = 0; i < p_m.connections.size(); i++) {
		const Connection &c = p_m.connections[i];
		Value all{ Value::ARRAY, Variant(), 0, c.binds };
		p_l.connect(nodes[c.from], "signal" + std::to_string(i), nodes[c.to], "heard", c.flags, c.binds.size() ? write(p_l, all, resources) : 0, c.unbinds);
	}
	return nodes[0];
}
inline Data calls(const Model &p_m, bool p_uids = true) {
	CallList l;
	return l.finish(build(l, p_m, p_uids));
}

// Reads the scene with Godot's own loader. Shared resources must still be shared.
struct Holds {
	const Model &m;
	std::vector<Object *> met;
	std::string wrong;
	explicit Holds(const Model &p_m) : m(p_m), met(p_m.resources.size(), nullptr) {}
	bool no(const std::string &p_why) {
		if (wrong.empty()) {
			wrong = p_why;
		}
		return false;
	}
	bool value(const Value &p_want, const Variant &p_got) {
		if (p_want.kind == Value::PLAIN) {
			return (p_want.plain.get_type() == p_got.get_type() && p_want.plain == p_got) || no("a value differs: " + std::string(String(p_got).left(60).utf8().get_data()));
		}
		if (p_want.kind == Value::RESOURCE) {
			Object *o = p_got.get_type() == Variant::OBJECT ? (Object *)p_got : nullptr;
			if (!o) {
				return no("a resource is gone");
			}
			if (met[p_want.resource]) {
				return met[p_want.resource] == o || no("a shared resource was copied");
			}
			met[p_want.resource] = o;
			const Thing &want = m.resources[p_want.resource];
			if (want.file.size()) {
				return (Object::cast_to<Resource>(o)->get_path() == String(want.file.c_str()) && OtherFiles::uid(want.file.c_str(), false) == uid(want.file) && Object::cast_to<Resource>(o)->get_save_class() == String(want.type.c_str())) || no("another file differs");
			}
			if (want.scene) {
				PackedScene *packed = Object::cast_to<PackedScene>(o);
				Holds inner(*want.scene);
				return packed && (inner.scene(packed) || no("in a scene inside: " + inner.wrong));
			}
			const MissingResource *r = Object::cast_to<MissingResource>(o);
			return (r && r->get_original_class() == String(m.resources[p_want.resource].type.c_str()) && things(m.resources[p_want.resource], [&](const std::string &p_n, bool &p_ok) { return o->get(p_n.c_str(), &p_ok); })) || no("a resource differs");
		}
		if (p_want.kind == Value::ARRAY) {
			if (p_got.get_type() != Variant::ARRAY || Array(p_got).size() != int(p_want.items.size())) {
				return no("an array differs");
			}
			for (size_t i = 0; i < p_want.items.size(); i++) {
				if (!value(p_want.items[i], Array(p_got)[i])) {
					return false;
				}
			}
			return true;
		}
		if (p_got.get_type() != Variant::DICTIONARY || Dictionary(p_got).size() * 2 != int(p_want.items.size())) {
			return no("a dictionary differs");
		}
		for (size_t i = 0; i < p_want.items.size(); i += 2) {
			if (!Dictionary(p_got).has(p_want.items[i].plain) || !value(p_want.items[i + 1], Dictionary(p_got)[p_want.items[i].plain])) {
				return no("a dictionary entry differs");
			}
		}
		return true;
	}
	bool things(const Thing &p_t, const std::function<Variant(const std::string &, bool &)> &p_get) {
		for (const Property &p : p_t.properties) {
			bool ok = false;
			const Variant v = p_get(p.name, ok);
			// Godot's saver leaves out a property that holds nothing.
			if (!ok ? !(p.value.kind == Value::PLAIN && p.value.plain.get_type() == Variant::NIL) : !value(p.value, v)) {
				return no("property " + p.name);
			}
		}
		return true;
	}
	bool scene(const Ref<PackedScene> &p_packed) {
		const Ref<SceneState> s = p_packed->get_state();
		int want = 0, editable = 0;
		for (const Spot &p : m.nodes) {
			want += p.saved();
			editable += p.editable;
		}
		if (s->get_node_count() != want) {
			return no("the number of nodes");
		}
		const auto plain_path = [](const NodePath &p_path) { return String(p_path).trim_prefix("./"); };
		int seen = 0;
		for (int i = 0; i < s->get_node_count(); i++) {
			for (size_t k = 0; k < m.nodes.size(); k++) {
				const Spot &p = m.nodes[k];
				if (plain_path(s->get_node_path(i)) != String(m.path(k).c_str())) {
					continue;
				}
				seen++;
				if (s->get_node_type(i) != StringName(p.open() ? "" : p.thing.type.c_str())) {
					return no("a node's type");
				}
				if (k && String(s->get_node_owner_path(i)) != (p.kind == Spot::INSIDE ? "" : ".")) {
					return no("a node's owner");
				}
				if (p.kind == Spot::LATER ? s->get_node_instance_placeholder(i) != String(m.resources[p.scene].file.c_str()) : (p.kind == Spot::INSTANCE || p.kind == Spot::INHERITED) && !value({ Value::RESOURCE, Variant(), p.scene, {} }, s->get_node_instance(i))) {
					return no("a node's scene");
				}
				if (s->get_node_index(i) != p.index) {
					return no("a node's place");
				}
				if (p.id && s->get_node_unique_id(i) != p.id) {
					return no("a node's number");
				}
				const Vector<String> nodes = s->get_node_deferred_nodepath_properties(i);
				if (nodes.size() != int(p.exports.size())) {
					return no("the number of exported nodes");
				}
				for (const Export &e : p.exports) {
					Variant expected = e.shape == Export::ONE ? Variant(NodePath(m.way(k, e.targets[0]).c_str())) : e.shape == Export::LIST ? Variant(Array())
																																			: Variant(Dictionary());
					for (size_t t = 0; e.shape != Export::ONE && t <= e.targets.size(); t++) {
						const Variant x = t < e.targets.size() ? Variant(NodePath(m.way(k, e.targets[t]).c_str())) : Variant();
						if (e.shape == Export::LIST) {
							Array list = expected;
							list.push_back(x);
						} else {
							Dictionary table = expected;
							table[int(t)] = x;
						}
					}
					bool found = false;
					for (int j = 0; j < s->get_node_property_count(i); j++) {
						found = found || (s->get_node_property_name(i, j) == StringName(e.name.c_str()) && s->get_node_property_value(i, j) == expected);
					}
					if (!found || !nodes.has(e.name.c_str())) {
						return no("an exported node");
					}
				}
				if (s->get_node_groups(i).size() != int(std::set<std::string>(p.groups.begin(), p.groups.end()).size())) {
					return no("a node's groups");
				}
				bool script = false;
				const bool same = things(p.thing, [&](const std::string &p_n, bool &p_ok) {
					for (int j = 0; j < s->get_node_property_count(i); j++) {
						if (s->get_node_property_name(i, j) == StringName(p_n.c_str())) {
							p_ok = true;
							return s->get_node_property_value(i, j);
						}
					}
					return Variant();
				});
				if (!same) {
					return false;
				}
				for (int j = 0; j < s->get_node_property_count(i); j++) {
					if (s->get_node_property_name(i, j) == StringName("script")) {
						const Script *code = Object::cast_to<Script>((Object *)s->get_node_property_value(i, j));
						script = code && code->get_source_code() == String(SCRIPT);
					}
				}
				if (script != p.script) {
					return no("a node's script");
				}
			}
		}
		if (s->get_editable_instances().size() != editable) {
			return no("the editable instances");
		}
		for (const NodePath &path : s->get_editable_instances()) {
			bool found = false;
			for (size_t k = 0; k < m.nodes.size(); k++) {
				found = found || (m.nodes[k].editable && String(path) == String(m.path(k).c_str()));
			}
			if (!found) {
				return no("an editable instance");
			}
		}
		if (s->get_connection_count() != int(m.connections.size())) {
			return no("the number of connections");
		}
		for (int i = 0; i < s->get_connection_count(); i++) {
			const Connection &c = m.connections[i];
			if (plain_path(s->get_connection_source(i)) != String(m.path(c.from).c_str()) || plain_path(s->get_connection_target(i)) != String(m.path(c.to).c_str()) || s->get_connection_signal(i) != StringName("signal" + itos(i)) || s->get_connection_method(i) != StringName("heard") || s->get_connection_flags(i) != c.flags || s->get_connection_unbinds(i) != c.unbinds || !value({ Value::ARRAY, Variant(), 0, c.binds }, s->get_connection_binds(i))) {
				return no("a connection");
			}
		}
		return seen == want || no("a node's path");
	}
};
inline Result holds(const Model &p_m, const Data &p_scene) { // Exit code 0 if the scene is what the model asks for.
	return child([&](const auto &) {
		GuestFile::bytes.resize(p_scene.size());
		memcpy(GuestFile::bytes.ptr(), p_scene.data(), p_scene.size());
		Holds h(p_m);
		if (!h.scene(read_scene())) {
			fprintf(stderr, "%s\n", h.wrong.c_str());
			fflush(stderr);
			_exit(1);
		}
	});
}
inline void show(std::ostream &p_o, const Model &p_m) {
	p_o << p_m.nodes.size() << " nodes, " << p_m.resources.size() << " resources, " << p_m.connections.size() << " connections:";
	for (const Spot &p : p_m.nodes) {
		p_o << " " << p.name << "<" << p.parent << (p.script ? " script" : "") << " kind " << p.kind << (p.editable ? " editable" : "") << (p.exports.size() ? " exports" : "");
		for (const Property &q : p.thing.properties) {
			p_o << " " << q.name << "/" << q.value.kind << ":" << String(q.value.plain).left(20).utf8().get_data();
		}
		p_o << ">";
	}
	const Result a = run(calls(p_m));
	p_o << "; to a scene: " << a;
	if (a.code) {
		return;
	}
	const Result b = run(a.out);
	p_o << "; holds: " << holds(p_m, a.out) << "; to calls: " << b;
	const auto hex = [&](const char *p_what, const Data &p_d) { if (p_d.size() < 1500) { p_o << "\n" << p_what << " "; for (const uint8_t x : p_d){ p_o << "0123456789abcdef"[x >> 4] << "0123456789abcdef"[x & 15];
} } };
	hex("calls", calls(p_m));
	hex("back", b.out);
	if (!b.code) {
		const Result c = run(b.out);
		p_o << "; again: " << c << (c.out == a.out ? " same" : " different");
	}
}
