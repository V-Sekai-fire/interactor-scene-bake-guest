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
	Thing t{ p_type, {} };
	for (int i = p_g.int_range(0, 4); i > 0; i--) {
		t.properties.push_back({ (p_g.int_range(0, 1) ? "tracks/" : "p") + std::to_string(i), value(p_g, p_resources) });
	}
	return t;
}
inline Model model(witness::RNG &p_g, const witness::Level &p_level) {
	Model m;
	for (int i = p_g.int_range(0, p_level.fin_bound); i > 0; i--) {
		m.resources.push_back(thing(p_g, "Kind" + std::to_string(p_g.int_range(0, 3)), m.resources.size()));
	}
	for (int i = 0, n = p_g.int_range(1, p_level.fin_bound); i < n; i++) {
		Place p{ thing(p_g, "Type" + std::to_string(p_g.int_range(0, 3)), m.resources.size()), "N" + std::to_string(i), i ? p_g.int_range(0, i - 1) : -1, {}, p_g.int_range(0, 4) == 0 };
		for (int k = p_g.int_range(0, 2); k > 0; k--) {
			p.groups.push_back("group" + std::to_string(k));
		}
		m.nodes.push_back(p);
	}
	return m;
}
inline std::vector<Model> smaller(const Model &p_m) {
	std::vector<Model> out;
	if (p_m.nodes.size() > 1) {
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
inline Data calls(const Model &p_m) {
	CallList l;
	std::vector<uint32_t> resources, nodes;
	const auto fill = [&](uint32_t p_r, const Thing &p_t) { for (const Property &p : p_t.properties){ l.set(p_r, p.name, write(l, p.value, resources));
} };
	for (const Thing &t : p_m.resources) {
		const uint32_t r = l.create(1, t.type);
		fill(r, t);
		resources.push_back(r);
	}
	for (const Place &p : p_m.nodes) {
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
		return seen == int(m.nodes.size()) || no("a node's path");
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
	p_o << p_m.nodes.size() << " nodes, " << p_m.resources.size() << " resources:";
	for (const Place &p : p_m.nodes) {
		p_o << " " << p.name << "<" << p.parent << (p.script ? " script" : "");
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
