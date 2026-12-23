#pragma once

// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-FileCopyrightText: 2014-present Godot Engine contributors
// SPDX-FileCopyrightText: 2007-2014 Juan Linietsky, Ariel Manzur
// SPDX-License-Identifier: MIT
// Packs trees that hold parts of other scenes. Godot's own pack() compares such a part with the other scene, which the
// guest does not have. So this one saves what the calls set, and the rest is as in scene/resources/packed_scene.cpp.
#include "godot_core.h"

// What the calls say about a node and a stand-in does not keep.
struct Place {
	enum Kind {
		MADE,
		INSTANCE, // The root of another scene inside this one.
		INSIDE, // A node that another scene brings.
		INHERITED, // The root of a scene that inherits another.
	} kind = MADE;
	Ref<Resource> scene;
	PackedInt32Array ids; // From the instance to the node. Godot finds the node by them when its name has changed.
	int index = -1; // Among the nodes with the same parent, if a call gave it.
	bool named = false;
	LocalVector<StringName> properties; // In the order they were set.
	bool open() const { return kind != MADE; } // Then it can have children that no call made.

	// Whether a property of this name is saved with a node.
	static bool saves(const StringName &p_name) {
		if (p_name == StringName("name") || p_name == StringName("owner") || p_name == StringName(META_PROPERTY_MISSING_RESOURCES)) {
			return false;
		}
		const GDType::Member *member = MissingNode::get_gdtype_static().members().getptr(p_name);
		return !member || (member->type == GDType::Member::Type::PROPERTY && (member->payload.property.property_info->usage & PROPERTY_USAGE_STORAGE));
	}
};

struct Link { // A signal connection.
	Node *from = nullptr, *to = nullptr;
	StringName signal, method;
	Vector<Variant> binds;
	int unbinds = 0, flags = 0;
};

class NodePacker {
	const HashMap<Object *, Place> &places;
	const LocalVector<Link> &links;
	Node *root;
	Ref<SceneState> state;
	HashMap<StringName, int> names;
	HashMap<Variant, int> values;
	HashMap<Node *, int> saved, paths;
	const char *wrong = nullptr;

	int name(const StringName &p_name) {
		const int *known = names.getptr(p_name);
		return known ? *known : names[p_name] = state->add_name(p_name);
	}
	int value(const Variant &p_v) {
		const int *known = values.getptr(p_v);
		return known ? *known : values[p_v] = state->add_value(p_v);
	}
	int place(Node *p_node) {
		const int *known = saved.getptr(p_node);
		if (!known) {
			known = paths.getptr(p_node);
		}
		return known ? *known : paths[p_node] = state->add_node_path(root->get_path_to(p_node), places[p_node].ids);
	}
	bool holds(const Node *p_node) const { return p_node == root || root->is_ancestor_of(p_node); }
	bool is_editable(const Node *p_node) const { return p_node != root && root->is_editable_instance(p_node); }
	static bool is_node_type(uint32_t p_type, const StringName &p_class) { return p_type == Variant::OBJECT && p_class == StringName("Node"); }
	static Node *node_in(const Variant &p_v) { return p_v.get_type() == Variant::OBJECT ? Object::cast_to<Node>((Object *)p_v) : nullptr; }
	// Exported nodes are saved as paths.
	Variant path(Node *p_from, const Variant &p_v) {
		Node *node = node_in(p_v);
		if (!node) {
			return p_v;
		}
		if (!holds(node)) {
			wrong = "an exported node is outside the scene";
			return Variant();
		}
		return p_from->get_path_to(node);
	}
	Variant path_all(Node *p_from, const Variant &p_v) {
		if (p_v.get_type() == Variant::ARRAY) {
			Array out;
			for (const Variant &x : Array(p_v)) {
				out.push_back(path(p_from, x));
			}
			return out;
		}
		if (p_v.get_type() == Variant::DICTIONARY) {
			Dictionary out;
			for (const KeyValue<Variant, Variant> &x : Dictionary(p_v)) {
				out[path(p_from, x.key)] = path(p_from, x.value);
			}
			return out;
		}
		return path(p_from, p_v);
	}
	static Vector<StringName> groups(const Node *p_node) {
		List<Node::GroupInfo> all;
		p_node->get_groups(&all);
		Vector<StringName> out;
		for (const Node::GroupInfo &group : all) {
			if (group.persistent) {
				out.push_back(group.name);
			}
		}
		return out;
	}
	bool is_saved(Node *p_node) const {
		const Place &p = places[p_node];
		return p_node == root || (p.kind == Place::INSIDE ? p.properties.size() || groups(p_node).size() : p_node->get_owner() == root);
	}

	void node(Node *p_node, int p_parent) {
		const Place &p = places[p_node];
		int here = -1;
		if (is_saved(p_node)) {
			if (p.kind == Place::INHERITED ? p_node != root : (p_node == root && p.open())) {
				wrong = p_node == root ? "the root belongs to another scene" : "an inherited root is not the root";
				return;
			}
			if ((p.kind == Place::INSTANCE || p.kind == Place::INHERITED) && !p.named) {
				wrong = "an instance has no name"; // Godot would take it from the other scene.
				return;
			}
			if (p.kind == Place::INHERITED) {
				state->set_base_scene(value(p.scene));
			}
			const int called = name(p_node->get_name());
			int instance = -1;
			if (p.kind == Place::INSTANCE) {
				instance = p_node->get_scene_instance_load_placeholder() ? value(p.scene->get_path()) | SceneState::FLAG_INSTANCE_IS_PLACEHOLDER : value(p.scene);
			}
			struct Property {
				int name, value;
				bool exported;
			};
			LocalVector<Property> properties;
			for (const StringName &property : p.properties) {
				const Variant v = p_node->get(property);
				const bool exported = holds_nodes(v);
				const int n = name(property);
				properties.push_back({ n, value(exported ? path_all(p_node, v) : v), exported });
			}
			LocalVector<int> grouped;
			for (const StringName &group : groups(p_node)) {
				grouped.push_back(name(group));
			}
			const int type = p.open() ? int(SceneState::TYPE_INSTANTIATED) : name(Object::cast_to<MissingNode>(p_node)->get_original_class());
			const int parent = p_node == root ? -1 : p_parent < 0 ? place(p_node->get_parent())
																  : p_parent;
			const int32_t id = p.kind != Place::INSIDE ? p_node->get_unique_scene_id() : p.ids.size() ? p.ids[p.ids.size() - 1]
																									  : int32_t(Node::UNIQUE_SCENE_ID_UNASSIGNED);
			// Later calls can move a node, but only a node that a call made has all its children here.
			const int index = p.index >= 0 && !places[p_node->get_parent()].open() ? p_node->get_index() : p.index;
			here = saved[p_node] = state->add_node(parent, p_node->get_owner() == root ? 0 : -1, type, called, instance, index, id);
			for (const Property &x : properties) {
				state->add_node_property(here, x.name, x.value, x.exported);
			}
			for (const int x : grouped) {
				state->add_node_group(here, x);
			}
		}
		if (is_editable(p_node)) {
			state->add_editable_instance(root->get_path_to(p_node));
		}
		for (int i = 0; i < p_node->get_child_count() && !wrong; i++) {
			node(p_node->get_child(i), here);
		}
	}
	bool plain(Node *p_node) const {
		const Place &p = places[p_node];
		if ((p.open() && is_saved(p_node)) || p.index >= 0 || is_editable(p_node)) {
			return false;
		}
		for (const StringName &property : p.properties) {
			if (holds_nodes(p_node->get(property))) {
				return false;
			}
		}
		for (int i = 0; i < p_node->get_child_count(); i++) {
			if (!plain(p_node->get_child(i))) {
				return false;
			}
		}
		return true;
	}

public:
	NodePacker(const HashMap<Object *, Place> &p_places, const LocalVector<Link> &p_links, Node *p_root) :
			places(p_places), links(p_links), root(p_root) {}
	// Whether an exported node, or a list of them, is in a property.
	static bool holds_nodes(const Variant &p_v) {
		if (p_v.get_type() == Variant::ARRAY) {
			const Array a = p_v;
			if (is_node_type(a.get_typed_builtin(), a.get_typed_class_name())) {
				return true;
			}
			for (const Variant &x : a) {
				if (node_in(x)) {
					return true;
				}
			}
			return false;
		}
		if (p_v.get_type() == Variant::DICTIONARY) {
			const Dictionary d = p_v;
			if (is_node_type(d.get_typed_key_builtin(), d.get_typed_key_class_name()) || is_node_type(d.get_typed_value_builtin(), d.get_typed_value_class_name())) {
				return true;
			}
			for (const KeyValue<Variant, Variant> &x : d) {
				if (node_in(x.key) || node_in(x.value)) {
					return true;
				}
			}
			return false;
		}
		return node_in(p_v);
	}
	// Whether Godot's own pack() can do it.
	bool plain() const {
		for (const Link &link : links) {
			if (holds(link.from)) {
				return false;
			}
		}
		return plain(root);
	}
	const char *pack(const Ref<PackedScene> &p_scene) { // What went wrong, or null.
		state = p_scene->get_state();
		state->clear();
		node(root, -1);
		for (const Link &link : links) {
			if (wrong) {
				break;
			}
			if (!holds(link.from)) {
				continue;
			}
			if (!holds(link.to)) {
				wrong = "a connection leaves the scene";
				break;
			}
			const int from = place(link.from), to = place(link.to), method = name(link.method), signal = name(link.signal);
			Vector<int> binds;
			for (const Variant &v : link.binds) {
				binds.push_back(value(v));
			}
			state->add_connection(from, to, signal, method, link.flags, link.unbinds, binds);
		}
		return wrong;
	}
};
