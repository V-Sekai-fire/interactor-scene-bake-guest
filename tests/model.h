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
struct Thing {
	std::string type;
	std::vector<Property> properties;
};
struct Place {
	Thing thing;
	std::string name;
	int parent = -1;
	std::vector<std::string> groups;
	bool script = false;
};
struct Model {
	std::vector<Thing> resources;
	std::vector<Place> nodes;
};

inline Variant plain(witness::RNG &g) {
	const int n = g.int_range(0, 5);
	switch (g.int_range(0, 17)) {
		case 0:
			return Variant();
		case 1:
			return g.int_range(0, 1) == 1;
		case 2:
			return g.int64_range(INT64_MIN, INT64_MAX);
		case 3:
			return g.float_range(-1e6, 1e6);
		case 4:
			return String::utf8("words ") + itos(g.int_range(0, 99));
		case 5:
			return Vector2(g.int_range(-9, 9), .5f);
		case 6:
			return Vector3(g.int_range(-9, 9), .25f, -1);
		case 7:
			return Quaternion(0, 0, 0, 1);
		case 8:
			return Color(.5f, .25f, 1, .125f);
		case 9:
			return Transform3D(Basis(), Vector3(g.int_range(-9, 9), 2, 3));
		case 10:
			return StringName("name" + itos(n));
		case 11:
			return NodePath("A/B:position:x");
		case 12: {
			PackedByteArray a;
			for (int i = 0; i < n * 3; i++) {
				a.push_back(g.int_range(0, 255));
			}
			return a;
		}
		case 13: {
			PackedInt32Array a;
			for (int i = 0; i < n; i++) {
				a.push_back(g.int_range(-9999, 9999));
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
			return Vector4(1, 2, 3, g.int_range(-9, 9));
	}
}
inline Value value(witness::RNG &g, int resources, int depth = 0) {
	Value v;
	const int kind = g.int_range(0, 9);
	if (kind < 2 && resources) {
		v.kind = Value::RESOURCE;
		v.resource = g.int_range(0, resources - 1);
	} else if (kind < 5 && depth < 3) {
		v.kind = kind == 2 ? Value::DICTIONARY : Value::ARRAY;
		for (int i = g.int_range(0, 3); i > 0; i--) {
			if (v.kind == Value::DICTIONARY) {
				Value key;
				key.plain = "key" + itos(i);
				v.items.push_back(key);
			}
			v.items.push_back(value(g, resources, depth + 1));
		}
	} else {
		v.plain = plain(g);
	}
	return v;
}
inline Thing thing(witness::RNG &g, const std::string &type, int resources) {
	Thing t{ type, {} };
	for (int i = g.int_range(0, 4); i > 0; i--) {
		t.properties.push_back({ (g.int_range(0, 1) ? "tracks/" : "p") + std::to_string(i), value(g, resources) });
	}
	return t;
}
inline Model model(witness::RNG &g, const witness::Level &level) {
	Model m;
	for (int i = g.int_range(0, level.fin_bound); i > 0; i--) {
		m.resources.push_back(thing(g, "Kind" + std::to_string(g.int_range(0, 3)), m.resources.size()));
	}
	for (int i = 0, n = g.int_range(1, level.fin_bound); i < n; i++) {
		Place p{ thing(g, "Type" + std::to_string(g.int_range(0, 3)), m.resources.size()), "N" + std::to_string(i), i ? g.int_range(0, i - 1) : -1, {}, g.int_range(0, 4) == 0 };
		for (int k = g.int_range(0, 2); k > 0; k--) {
			p.groups.push_back("group" + std::to_string(k));
		}
		m.nodes.push_back(p);
	}
	return m;
}
inline std::vector<Model> smaller(const Model &m) {
	std::vector<Model> out;
	if (m.nodes.size() > 1) {
		Model s = m;
		s.nodes.pop_back();
		out.push_back(s);
	}
	for (size_t i = 0; i < m.nodes.size(); i++) {
		if (m.nodes[i].groups.size()) {
			Model s = m;
			s.nodes[i].groups.clear();
			out.push_back(s);
		}
		if (m.nodes[i].script) {
			Model s = m;
			s.nodes[i].script = false;
			out.push_back(s);
		}
		for (size_t k = 0; k < m.nodes[i].thing.properties.size(); k++) {
			Model s = m;
			s.nodes[i].thing.properties.erase(s.nodes[i].thing.properties.begin() + k);
			out.push_back(s);
		}
	}
	for (size_t i = 0; i < m.resources.size(); i++) {
		if (m.resources[i].properties.size()) {
			Model s = m;
			s.resources[i].properties.pop_back();
			out.push_back(s);
		}
	}
	return out;
}

inline uint32_t write(CallList &l, const Value &v, const std::vector<uint32_t> &resources) {
	if (v.kind == Value::RESOURCE) {
		return resources[v.resource];
	}
	if (v.kind == Value::PLAIN) {
		return l.value(v.plain);
	}
	const uint32_t r = l.value(v.kind == Value::ARRAY ? Variant(Array()) : Variant(Dictionary()));
	if (v.kind == Value::ARRAY) {
		for (const Value &x : v.items) {
			l.call(r, "push_back", { write(l, x, resources) });
		}
	} else {
		for (size_t i = 0; i < v.items.size(); i += 2) {
			const uint32_t k = write(l, v.items[i], resources), x = write(l, v.items[i + 1], resources);
			l.call(r, "set", { k, x });
		}
	}
	return r;
}
inline const char *SCRIPT = "extends Node\nvar p1 := 1\n";
inline Data calls(const Model &m) {
	CallList l;
	std::vector<uint32_t> resources, nodes;
	const auto fill = [&](uint32_t r, const Thing &t) { for (const Property &p : t.properties){ l.set(r, p.name, write(l, p.value, resources));
} };
	for (const Thing &t : m.resources) {
		const uint32_t r = l.create(1, t.type);
		fill(r, t);
		resources.push_back(r);
	}
	for (const Place &p : m.nodes) {
		const uint32_t n = l.node(p.thing.type, p.name);
		fill(n, p.thing);
		if (p.script) {
			const uint32_t s = l.create(1, "GDScript");
			l.set(s, "script/source", l.value(SCRIPT));
			l.set(n, "script", s);
		}
		for (const std::string &g : p.groups) {
			l.call(n, "add_to_group", { l.value(StringName(g.c_str())), l.value(true) });
		}
		if (p.parent >= 0) {
			l.add(nodes[p.parent], n, nodes[0]);
		}
		nodes.push_back(n);
	}
	return l.finish(nodes[0]);
}

// Reads the scene with Godot's own loader. Shared resources must still be shared.
struct Holds {
	const Model &m;
	std::vector<Object *> met;
	std::string wrong;
	explicit Holds(const Model &p_m) : m(p_m), met(p_m.resources.size(), nullptr) {}
	bool no(const std::string &why) {
		if (wrong.empty()) {
			wrong = why;
		}
		return false;
	}
	bool value(const Value &want, const Variant &got) {
		if (want.kind == Value::PLAIN) {
			return (want.plain.get_type() == got.get_type() && want.plain == got) || no("a value differs: " + std::string(String(got).left(60).utf8().get_data()));
		}
		if (want.kind == Value::RESOURCE) {
			Object *o = got.get_type() == Variant::OBJECT ? (Object *)got : nullptr;
			if (!o) {
				return no("a resource is gone");
			}
			if (met[want.resource]) {
				return met[want.resource] == o || no("a shared resource was copied");
			}
			met[want.resource] = o;
			const MissingResource *r = Object::cast_to<MissingResource>(o);
			return (r && r->get_original_class() == String(m.resources[want.resource].type.c_str()) && things(m.resources[want.resource], [&](const std::string &n, bool &ok) { return o->get(n.c_str(), &ok); })) || no("a resource differs");
		}
		if (want.kind == Value::ARRAY) {
			if (got.get_type() != Variant::ARRAY || Array(got).size() != int(want.items.size())) {
				return no("an array differs");
			}
			for (size_t i = 0; i < want.items.size(); i++) {
				if (!value(want.items[i], Array(got)[i])) {
					return false;
				}
			}
			return true;
		}
		if (got.get_type() != Variant::DICTIONARY || Dictionary(got).size() * 2 != int(want.items.size())) {
			return no("a dictionary differs");
		}
		for (size_t i = 0; i < want.items.size(); i += 2) {
			if (!Dictionary(got).has(want.items[i].plain) || !value(want.items[i + 1], Dictionary(got)[want.items[i].plain])) {
				return no("a dictionary entry differs");
			}
		}
		return true;
	}
	bool things(const Thing &t, const std::function<Variant(const std::string &, bool &)> &get) {
		for (const Property &p : t.properties) {
			bool ok = false;
			const Variant v = get(p.name, ok);
			// Godot's saver leaves out a property that holds nothing.
			if (!ok ? !(p.value.kind == Value::PLAIN && p.value.plain.get_type() == Variant::NIL) : !value(p.value, v)) {
				return no("property " + p.name);
			}
		}
		return true;
	}
	bool scene(const Ref<PackedScene> &packed) {
		const Ref<SceneState> s = packed->get_state();
		if (s->get_node_count() != int(m.nodes.size())) {
			return no("the number of nodes");
		}
		std::vector<std::string> paths;
		for (const Place &p : m.nodes) {
			paths.push_back(p.parent < 0 ? "." : p.parent == 0 ? "./" + p.name
															   : paths[p.parent] + "/" + p.name);
		}
		int seen = 0;
		for (int i = 0; i < s->get_node_count(); i++) {
			for (size_t k = 0; k < m.nodes.size(); k++) {
				const Place &p = m.nodes[k];
				if (String(s->get_node_path(i)) != String(paths[k].c_str())) {
					continue;
				}
				seen++;
				if (s->get_node_type(i) != StringName(p.thing.type.c_str())) {
					return no("a node's type");
				}
				if (k && String(s->get_node_owner_path(i)) != ".") {
					return no("a node's owner");
				}
				if (s->get_node_groups(i).size() != int(std::set<std::string>(p.groups.begin(), p.groups.end()).size())) {
					return no("a node's groups");
				}
				bool script = false;
				const bool same = things(p.thing, [&](const std::string &n, bool &ok) {
					for (int j = 0; j < s->get_node_property_count(i); j++) {
						if (s->get_node_property_name(i, j) == StringName(n.c_str())) {
							ok = true;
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
		return seen == int(m.nodes.size()) || no("a node's path");
	}
};
inline Result holds(const Model &m, const Data &scene) { // Exit code 0 if the scene is what the model asks for.
	return child([&](const auto &) {
		GuestFile::bytes.resize(scene.size());
		memcpy(GuestFile::bytes.ptr(), scene.data(), scene.size());
		Holds h(m);
		if (!h.scene(read_scene())) {
			fprintf(stderr, "%s\n", h.wrong.c_str());
			fflush(stderr);
			_exit(1);
		}
	});
}
inline void show(std::ostream &o, const Model &m) {
	o << m.nodes.size() << " nodes, " << m.resources.size() << " resources:";
	for (const Place &p : m.nodes) {
		o << " " << p.name << "<" << p.parent << (p.script ? " script" : "");
		for (const Property &q : p.thing.properties) {
			o << " " << q.name << "/" << q.value.kind << ":" << String(q.value.plain).left(20).utf8().get_data();
		}
		o << ">";
	}
	const Result a = run(calls(m));
	o << "; to a scene: " << a;
	if (a.code) {
		return;
	}
	const Result b = run(a.out);
	o << "; holds: " << holds(m, a.out) << "; to calls: " << b;
	const auto hex = [&](const char *what, const Data &d) { if (d.size() < 1500) { o << "\n" << what << " "; for (const uint8_t x : d){ o << "0123456789abcdef"[x >> 4] << "0123456789abcdef"[x & 15];
} } };
	hex("calls", calls(m));
	hex("back", b.out);
	if (!b.code) {
		const Result c = run(b.out);
		o << "; again: " << c << (c.out == a.out ? " same" : " different");
	}
}
