#pragma once

// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-License-Identifier: MIT
// Refuses a scene that can do more than its profile allows. It looks at the finished scene, and so at every value that
// Godot will load, however the value got there. What guest/profiles.txt does not list needs the profile "unsafe".
#include "godot_core.h"
#include "profile.h"

// From guest/data.S.
extern "C" const char profiles_text[], performer_script[], performer_idle_script[];

// The scripts that the guest carries.
class KnownScript {
	static const auto &all() {
		static const KnownScript scripts[] = { { "performer", performer_script }, { "performer_idle", performer_idle_script } };
		return scripts;
	}

public:
	const char *name, *source;
	static const KnownScript *find(const String &p_name) {
		for (const KnownScript &script : all()) {
			if (p_name == script.name) {
				return &script;
			}
		}
		return nullptr;
	}
	static bool has_source(const Variant &p_source) {
		for (const KnownScript &script : all()) {
			if (p_source.get_type() == Variant::STRING && String(p_source) == String::utf8(script.source)) {
				return true;
			}
		}
		return false;
	}
};

// Names of variables, each after any number of "not", joined with "and" and "or". It reads, and calls nothing.
inline bool is_safe_expression(const Variant &p_v) {
	if (p_v.get_type() != Variant::STRING) {
		return false;
	}
	bool wants_name = true;
	for (const String &word : String(p_v).split(" ", false)) {
		const bool joins = word == "and" || word == "or";
		if (wants_name ? joins : !joins) {
			return false;
		}
		if (word == "not") {
			continue;
		}
		for (int i = 0; i < word.length(); i++) {
			const char32_t c = word[i];
			if (!(c >= 'a' && c <= 'z') && c != '_' && !(i && c >= '0' && c <= '9')) {
				return false;
			}
		}
		wants_name = joins;
	}
	return !wants_name || String(p_v).is_empty();
}

class ProfileCheck {
	// What to look at in the value of a property, besides what is looked at in every value.
	enum class Rule {
		ANY,
		PATH, // Is a path to a node of the same scene.
		TRACK_TYPE, // Does not call methods.
		TRACK_PATH,
		EXPRESSION,
		SCRIPT,
		SOURCE, // Is the code of a known script.
	};
	struct Property {
		String name; // Can hold patterns.
		Profile needed;
		Rule rule;
	};
	struct Class {
		String parent;
		Profile needed;
		LocalVector<Property> properties;
	};
	static constexpr int ANYWHERE = INT_MAX;

	const Profile chosen;
	const char *subject; // What is refused: a call list or a scene.
	HashMap<String, Class> classes;
	HashMap<String, Profile> methods, files;
	HashSet<Object *> seen;

	[[noreturn]] void refuse(const char *p_what, const String &p_name, Profile p_needed) const {
		fprintf(stderr, "%s: refused %s %s: needs the profile %s\n", subject, p_what, p_name.utf8().get_data(), profile_name(p_needed));
		_exit(65);
	}
	void need(const char *p_what, const String &p_name, Profile p_needed) const {
		if (!profile_allows(chosen, p_needed)) {
			refuse(p_what, p_name, p_needed);
		}
	}
	void need(const char *p_what, const String &p_name, const Profile *p_needed) const { need(p_what, p_name, p_needed ? *p_needed : Profile::UNSAFE); }

	static Rule rule_of(const String &p_name) {
		static constexpr struct {
			const char *name;
			Rule rule;
		} RULES[] = { { "path", Rule::PATH }, { "track_type", Rule::TRACK_TYPE }, { "track_path", Rule::TRACK_PATH }, { "expression", Rule::EXPRESSION }, { "script", Rule::SCRIPT }, { "source", Rule::SOURCE } };
		for (const auto &x : RULES) {
			if (p_name == x.name) {
				return x.rule;
			}
		}
		CRASH_NOW_MSG("guest/profiles.txt has an unknown rule");
	}
	void read_list() {
		Class *current = nullptr;
		for (const String &line : String::utf8(profiles_text).split("\n", false)) {
			if (line.begins_with("#")) {
				continue;
			}
			const Vector<String> words = line.strip_edges().split(" ", false);
			Profile needed;
			CRASH_COND_MSG(words.size() < 2 || !profile_from_name(words[0].utf8().get_data(), needed), "guest/profiles.txt has a line without a profile");
			if (line.begins_with("\t")) {
				for (int i = 1; i < words.size(); i++) {
					const Vector<String> parts = words[i].split(":");
					current->properties.push_back({ parts[0], needed, parts.size() > 1 ? rule_of(parts[1]) : Rule::ANY });
				}
			} else if (words[1] == "class") {
				current = &classes[words[2]];
				*current = { words[4], needed, {} };
			} else {
				for (int i = 2; i < words.size(); i++) {
					(words[1] == "files" ? files : methods)[words[i]] = needed;
				}
			}
		}
	}

	// A number is written in one way only, or two properties could name the same thing.
	static bool is_number(const String &p_s) {
		for (int i = 0; i < p_s.length(); i++) {
			if (!is_digit(p_s[i])) {
				return false;
			}
		}
		return p_s.length() && p_s.length() < 10 && (p_s.length() == 1 || p_s[0] != '0');
	}
	static bool fits(const String &p_name, const String &p_pattern) {
		if (p_name == p_pattern) {
			return !p_pattern.contains_char('*') && !p_pattern.contains_char('#');
		}
		if (p_pattern.ends_with("**")) {
			return p_name.begins_with(p_pattern.trim_suffix("**"));
		}
		const Vector<String> parts = p_name.split("/"), wanted = p_pattern.split("/");
		if (parts.size() != wanted.size()) {
			return false;
		}
		for (int i = 0; i < parts.size(); i++) {
			const String &want = wanted[i];
			if (want == "*") {
				continue;
			}
			if (want.ends_with("#") ? !parts[i].begins_with(want.trim_suffix("#")) || !is_number(parts[i].substr(want.length() - 1)) : parts[i] != want) {
				return false;
			}
		}
		return true;
	}
	bool is_a(const String &p_class, const char *p_parent) const {
		String name = p_class;
		while (const Class *known = classes.getptr(name)) {
			if (name == p_parent) {
				return true;
			}
			name = known->parent;
		}
		return false;
	}
	const Property *find(const Class &p_class, const String &p_name) const {
		for (const Property &property : p_class.properties) {
			if (fits(p_name, property.name)) {
				return &property;
			}
		}
		return nullptr;
	}
	// The property of a class. If the class is not known, it is the one that needs most of those with this name.
	const Property *find(const String &p_class, const String &p_name) const {
		if (!p_class.is_empty()) {
			String name = p_class;
			while (const Class *known = classes.getptr(name)) {
				if (const Property *property = find(*known, p_name)) {
					return property;
				}
				name = known->parent;
			}
			return nullptr;
		}
		const Property *most = nullptr;
		for (const KeyValue<String, Class> &known : classes) {
			const Property *property = find(known.value, p_name);
			if (property && (!most || !profile_allows(most->needed, property->needed) || (most->needed == property->needed && most->rule == Rule::ANY))) {
				most = property;
			}
		}
		return most;
	}
	void check_class(const String &p_class, const char *p_base) const {
		const Class *known = classes.getptr(p_class);
		need("class", p_class, known && is_a(p_class, p_base) ? &known->needed : nullptr);
	}

	// Whether a path stays in the scene. The node that has it is p_depth nodes below the root.
	static bool stays(const NodePath &p_path, int p_depth) {
		if (p_path.is_absolute()) {
			return false;
		}
		int depth = p_depth;
		for (const StringName &part : p_path.get_names()) {
			const String name = part;
			if (name.begins_with("%")) {
				return false; // A name that is unique in the scene, or else in the one that holds it.
			}
			if (name.is_empty() || name.contains_char('/') || name.contains_char(':')) {
				return false; // No node has it, but as text the path would be another one.
			}
			if (name != ".") {
				depth += name == ".." ? -1 : 1;
			}
			if (depth < 0) {
				return false;
			}
		}
		return true;
	}
	void check_file(const String &p_path) const {
		const Profile *needed = files.getptr(p_path.get_extension());
		const String inside = p_path.trim_prefix("res://");
		if (inside == p_path || inside.contains_char(':') || inside.contains_char('\\')) {
			needed = nullptr;
		}
		for (const String &part : inside.split("/")) {
			if (part.is_empty() || part.begins_with(".")) {
				needed = nullptr; // Above the project, or in a folder that Godot hides.
			}
		}
		need("file", p_path, needed);
	}
	// A track can set any property of a node, so it needs a property that any node may have.
	void check_track_path(const Object *p_animation, const String &p_name, const Variant &p_v) const {
		const Variant type = p_animation ? p_animation->get(p_name.trim_suffix("path") + "type") : Variant();
		if (p_v.get_type() != Variant::NODE_PATH || type.get_type() != Variant::STRING) {
			refuse("property", p_name, Profile::UNSAFE);
		}
		const NodePath path = p_v;
		if (String(type) != "value" && String(type) != "bezier") {
			return;
		}
		static const char *parts[] = { "x", "y", "z", "w", "r", "g", "b", "a", "origin", "basis", "position", "size", "end" };
		if (!path.get_subname_count()) {
			refuse("path", String(path), Profile::UNSAFE);
		}
		for (int i = 0; i < path.get_subname_count(); i++) {
			const String name = path.get_subname(i);
			bool part = false;
			for (const char *x : parts) {
				part = part || (i && name == x);
			}
			if (part) {
				continue;
			}
			const Property *property = find(String(), name);
			need("track of", name, property && property->rule == Rule::ANY ? &property->needed : nullptr);
		}
	}

	void check_property(const Object *p_owner, const String &p_class, const String &p_name, const Variant &p_v, int p_depth) {
		if (p_name.begins_with("metadata/")) {
			// The editor follows some of its own, such as the UID of a script.
			if (p_name.begins_with("metadata/_") && p_name != "metadata/_edit_lock_" && p_name != "metadata/_edit_group_") {
				need("property", p_name, Profile::UNSAFE);
			}
			value(p_v, p_depth);
			return;
		}
		const Property *property = find(p_class, p_name);
		need("property", p_name, property ? &property->needed : nullptr);
		bool right = true;
		switch (property->rule) {
			case Rule::ANY:
				break;
			case Rule::PATH:
				right = p_v.get_type() == Variant::NODE_PATH; // Godot would turn a string into one.
				break;
			case Rule::TRACK_TYPE: {
				static const char *types[] = { "value", "bezier", "position_3d", "rotation_3d", "scale_3d", "blend_shape", "audio", "animation" };
				right = false;
				for (const char *type : types) {
					right = right || (p_v.get_type() == Variant::STRING && String(p_v) == type);
				}
			} break;
			case Rule::TRACK_PATH:
				check_track_path(p_owner, p_name, p_v);
				break;
			case Rule::EXPRESSION:
				right = is_safe_expression(p_v);
				break;
			case Rule::SCRIPT: {
				const GDScript *script = Object::cast_to<GDScript>(p_v.get_validated_object());
				right = script && script->is_built_in() && is_a(p_class, "Node") && KnownScript::has_source(script->get("script/source"));
			} break;
			case Rule::SOURCE:
				right = KnownScript::has_source(p_v);
				break;
		}
		if (!right) {
			refuse("value of", p_name, Profile::UNSAFE);
		}
		value(p_v, p_depth);
	}
	void value(const Variant &p_v, int p_depth) {
		switch (p_v.get_type()) {
			case Variant::ARRAY:
				for (const Variant &x : Array(p_v)) {
					value(x, p_depth);
				}
				break;
			case Variant::DICTIONARY:
				for (const KeyValue<Variant, Variant> &x : Dictionary(p_v)) {
					value(x.key, p_depth);
					value(x.value, p_depth);
				}
				break;
			case Variant::NODE_PATH:
				if (p_depth != ANYWHERE && !stays(p_v, p_depth)) {
					refuse("path", String(NodePath(p_v)), Profile::UNSAFE);
				}
				break;
			case Variant::OBJECT:
				if (Object *o = p_v) {
					object(o);
				}
				break;
			case Variant::RID:
			case Variant::CALLABLE:
			case Variant::SIGNAL:
				refuse("value of type", Variant::get_type_name(p_v.get_type()), Profile::UNSAFE);
			default:
				break;
		}
	}
	void object(Object *p_o) {
		if (seen.has(p_o)) {
			return;
		}
		seen.insert(p_o);
		const Resource *resource = Object::cast_to<Resource>(p_o);
		if (!resource) {
			refuse("class", p_o->get_class(), Profile::UNSAFE);
		}
		const String type = resource->get_save_class();
		check_class(type, "Resource");
		if (!resource->is_built_in()) {
			check_file(resource->get_path());
			return;
		}
		contents(p_o, type);
	}
	void contents(Object *p_o, const String &p_type) {
		if (const PackedScene *packed = Object::cast_to<PackedScene>(p_o)) {
			table(packed->get_state()->get_bundled_scene());
		}
		List<PropertyInfo> list;
		p_o->get_property_list(&list);
		for (const PropertyInfo &p : list) {
			if (!(p.usage & PROPERTY_USAGE_STORAGE) || p.name == "_bundled" || p.name == "resource_path" || p.name == META_PROPERTY_MISSING_RESOURCES) {
				continue;
			}
			const Variant v = p_o->get(p.name);
			if (p.name != "script" || v.get_type() != Variant::NIL) {
				check_property(p_o, p_type, p.name, v, 0);
			}
		}
		const Dictionary others = p_o->get_meta(META_MISSING_RESOURCES, Dictionary());
		for (const KeyValue<Variant, Variant> &x : others) {
			check_property(p_o, p_type, x.key, x.value, 0);
		}
	}
	void table(const Dictionary &p_d) {
		const Vector<String> names = p_d["names"];
		const Array values = p_d["variants"], paths = p_d["node_paths"];
		for (const Variant &v : values) {
			value(v, ANYWHERE); // Godot loads all of them, used or not.
		}
		for (const Variant &path : paths) {
			value(path, 0);
		}
		for (const Variant &path : Array(p_d["editable_instances"])) {
			value(path, 0);
		}
		struct Row {
			String type; // Empty if another scene brings the node.
			int depth;
		};
		LocalVector<Row> rows;
		const auto depth_of = [&](int p_id) { return p_id < 0 ? -1 : p_id & SceneState::FLAG_ID_IS_PATH ? 0
																										: rows[p_id].depth; };
		const Vector<int> nodes = p_d["nodes"], conns = p_d["conns"];
		const int *at = nodes.ptr();
		for (int i = 0; i < int(p_d["node_count"]); i++) {
			if (at[2] != SceneState::TYPE_INSTANTIATED) {
				check_class(names[at[2]], "Node");
			}
			// Godot prefers the other scene to the class.
			const bool other = at[2] == SceneState::TYPE_INSTANTIATED || at[4] >= 0 || (i == 0 && int(p_d.get("base_scene", -1)) >= 0);
			const Row row = { other ? String() : names[at[2]], depth_of(at[0]) + 1 };
			rows.push_back(row);
			if (at[4] >= 0 && at[4] & SceneState::FLAG_INSTANCE_IS_PLACEHOLDER) {
				check_file(values[at[4] & SceneState::FLAG_MASK]);
			}
			// Without this property, such a node reaches for the nodes above it.
			bool rooted = row.depth > 0 || !is_a(row.type, "AnimationMixer");
			int n = at[5];
			for (at += 6; n; n--, at += 2) {
				const String name = names[at[0] & SceneState::FLAG_PROP_NAME_MASK];
				if (at[0] & SceneState::FLAG_PATH_PROPERTY_IS_NODE) {
					need("exported node", name, Profile::UNSAFE);
				}
				check_property(nullptr, row.type, name, values[at[1]], row.depth);
				rooted = rooted || name == "root_node";
			}
			if (!rooted) {
				refuse("root without root_node", row.type, Profile::UNSAFE);
			}
			at += 1 + at[0];
		}
		at = conns.ptr();
		for (int i = 0; i < int(p_d["conn_count"]); i++, at += 7 + at[5]) {
			const bool known = !(at[1] & SceneState::FLAG_ID_IS_PATH) && !rows[at[1]].type.is_empty();
			need("connection to", names[at[3]], known && !at[5] ? methods.getptr(names[at[3]]) : nullptr);
		}
	}

	// Godot would follow a UID and not the path, and only the path was checked. Without a UID it takes the path.
	void leave_out_uids() const {
		for (KeyValue<String, ResourceUID::ID> &x : OtherFiles::uids) {
			if (x.value != ResourceUID::INVALID_ID) {
				fprintf(stderr, "%s: left out the UID of %s\n", subject, x.key.utf8().get_data());
				x.value = ResourceUID::INVALID_ID;
			}
		}
	}

public:
	ProfileCheck(Profile p_chosen, const char *p_subject) :
			chosen(p_chosen), subject(p_subject) {
		if (chosen != Profile::UNSAFE) {
			read_list();
		}
	}
	// Whether a function of the guest itself can be called.
	void maker(const String &p_name) const {
		if (p_name == "load" || p_name == "known_script" || p_name == "safe_expression") {
			need("call", p_name, Profile::WRAPPED);
		}
	}
	void scene(const Ref<PackedScene> &p_scene) {
		if (chosen != Profile::UNSAFE) {
			seen.insert(p_scene.ptr());
			contents(p_scene.ptr(), "PackedScene"); // Its own path is where Godot read it from.
			leave_out_uids();
		}
	}
};
