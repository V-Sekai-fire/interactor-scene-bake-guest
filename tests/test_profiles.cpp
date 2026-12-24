// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-License-Identifier: MIT
// Tests of the profiles: what each refuses, wherever it is in a scene, and that a wider one changes nothing.
#include "model.h"

static const Vector<int> NO_NUMBERS;

// Something that not every profile allows. It is a value, or a change to a node.
struct Planted {
	const char *name;
	Profile needed;
	std::function<uint32_t(CallList &)> value;
	std::function<void(CallList &, uint32_t, uint32_t)> change; // Of a root and a node below it.
};
static uint32_t script(CallList &p_l, const std::string &p_source) {
	const uint32_t s = p_l.create(1, "GDScript");
	p_l.set(s, "script/source", p_l.value(String::utf8(p_source.c_str())));
	return s;
}
static uint32_t track(CallList &p_l, const Variant &p_type, const Variant &p_path, const std::string &p_index = "0") {
	const uint32_t a = p_l.create(1, "Animation");
	p_l.set(a, "tracks/" + p_index + "/type", p_l.value(p_type));
	p_l.set(a, "tracks/" + p_index + "/path", p_l.value(p_path));
	p_l.set(a, "tracks/" + p_index + "/keys", p_l.value(Dictionary()));
	return a;
}
static uint32_t expression(CallList &p_l, const Variant &p_text) {
	const uint32_t t = p_l.create(1, "AnimationNodeStateMachineTransition");
	p_l.set(t, "advance_expression", p_l.value(p_text));
	return t;
}
static std::string performer() {
	const Data d = load(folder() + "/../guest/performer.gd");
	return std::string(d.begin(), d.end());
}
static uint32_t with_table(CallList &p_l, const std::function<void(Dictionary &)> &p_make) {
	Dictionary d;
	d["names"] = Vector<String>({ "Node3D", "Root" });
	d["variants"] = Array();
	d["node_count"] = 1;
	d["nodes"] = Vector<int>({ -1, -1, 0, 1, -1, 0, 0 });
	d["conn_count"] = 0;
	d["conns"] = NO_NUMBERS;
	d["node_paths"] = Array();
	d["version"] = 3;
	p_make(d);
	const uint32_t s = p_l.create(1, "PackedScene");
	p_l.set(s, "_bundled", p_l.value(d));
	return s;
}
static uint32_t child_of(CallList &p_l, uint32_t p_root, uint32_t p_node, const std::string &p_type) {
	const uint32_t n = p_l.node(p_type, "Extra");
	p_l.add(p_node, n, p_root);
	return n;
}
static std::function<void(CallList &, uint32_t, uint32_t)> sets(const std::string &p_name, const Variant &p_v) {
	return [=](CallList &p_l, uint32_t, uint32_t p_node) { p_l.set(p_node, p_name, p_l.value(p_v)); };
}
static std::function<void(CallList &, uint32_t, uint32_t)> adds(const std::string &p_type, const std::string &p_name = "", const Variant &p_v = Variant()) {
	return [=](CallList &p_l, uint32_t p_root, uint32_t p_node) {
		const uint32_t n = child_of(p_l, p_root, p_node, p_type);
		if (!p_name.empty()) {
			p_l.set(n, p_name, p_l.value(p_v));
		}
	};
}
static const std::vector<Planted> &planted() {
	const Profile wrapped = Profile::WRAPPED, unsafe = Profile::UNSAFE;
	static const std::vector<Planted> all = {
		{ "a script", unsafe, [](CallList &p_l) { return script(p_l, "extends Node\n"); }, nullptr },
		{ "a changed known script", unsafe, [](CallList &p_l) { return script(p_l, performer() + "\n"); }, nullptr },
		{ "a script in another language", unsafe, [](CallList &p_l) { return p_l.create(1, "CSharpScript"); }, nullptr },
		{ "a script on a node", unsafe, nullptr, [](CallList &p_l, uint32_t, uint32_t p_n) { p_l.set(p_n, "script", script(p_l, "extends Node3D\n")); } },
		{ "a script on a node of another scene", unsafe, nullptr, [](CallList &p_l, uint32_t p_r, uint32_t p_n) { const uint32_t i = p_l.instance(p_l.pack(p_l.node("Node3D", "Kid")), "Kid"); p_l.add(p_n, i, p_r); p_l.set(i, "script", script(p_l, performer())); } },
		{ "a script of another file", unsafe, nullptr, [](CallList &p_l, uint32_t, uint32_t p_n) { p_l.set(p_n, "script", p_l.load("res://a.res", "GDScript")); } },
		{ "a script on a resource", unsafe, [](CallList &p_l) { const uint32_t r = p_l.create(1, "StandardMaterial3D"); p_l.set(r, "script", p_l.call(UINT32_MAX, "known_script", { p_l.value("performer") })); return r; }, nullptr },
		{ "a variable of a script", unsafe, nullptr, sets("speed", 3) },
		{ "an unknown resource", unsafe, [](CallList &p_l) { return p_l.create(1, "Shader"); }, nullptr },
		{ "a node as a resource", unsafe, [](CallList &p_l) { return p_l.create(1, "Node3D"); }, nullptr },
		{ "an unknown node", unsafe, nullptr, adds("HTTPRequest") },
		{ "a resource as a node", unsafe, nullptr, adds("BoxMesh") },
		{ "an unknown property of a known class", unsafe, nullptr, adds("AnimationPlayer", "movie_quit_on_finish", true) },
		{ "the property of another class", unsafe, nullptr, adds("Node3D", "mesh", 1) },
		{ "a file path in a texture", unsafe, [](CallList &p_l) { const uint32_t r = p_l.create(1, "CompressedTexture2D"); p_l.set(r, "load_path", p_l.value("user://x")); return r; }, nullptr },
		{ "a track that calls", unsafe, [](CallList &p_l) { return track(p_l, "method", NodePath("A")); }, nullptr },
		{ "a track of another string type", unsafe, [](CallList &p_l) { const uint32_t a = p_l.create(1, "Animation"); p_l.set(a, "tracks/0/type", p_l.value(StringName("method"))); return a; }, nullptr },
		{ "a track with an odd number", unsafe, [](CallList &p_l) { return track(p_l, "audio", NodePath("A"), "00"); }, nullptr },
		{ "a track without a number", unsafe, [](CallList &p_l) { return track(p_l, "audio", NodePath("A"), "x"); }, nullptr },
		{ "a track that leaves the scene", unsafe, [](CallList &p_l) { return track(p_l, "position_3d", NodePath("A/../../B")); }, nullptr },
		{ "a track with an absolute path", unsafe, [](CallList &p_l) { return track(p_l, "position_3d", NodePath("/root/A")); }, nullptr },
		{ "a track with a path in a name", unsafe, [](CallList &p_l) { return track(p_l, "position_3d", NodePath(Vector<StringName>({ "A", "../.." }), false)); }, nullptr },
		{ "a track of a node of another scene", unsafe, nullptr, [](CallList &p_l, uint32_t p_r, uint32_t p_n) { const uint32_t i = p_l.instance(p_l.pack(p_l.node("Node3D", "Kid")), "Kid"); p_l.add(p_n, i, p_r); p_l.set(i, "tracks/0/path", p_l.value(NodePath("A"))); } },
		{ "a track to a unique name", unsafe, [](CallList &p_l) { return track(p_l, "position_3d", NodePath("%A")); }, nullptr },
		{ "a track whose path is a string", unsafe, [](CallList &p_l) { return track(p_l, "position_3d", "A"); }, nullptr },
		{ "a track of a script", unsafe, [](CallList &p_l) { return track(p_l, "value", NodePath("A:script")); }, nullptr },
		{ "a track of a path", unsafe, [](CallList &p_l) { return track(p_l, "value", NodePath("A:root_node")); }, nullptr },
		{ "a track of an expression", unsafe, [](CallList &p_l) { return track(p_l, "value", NodePath("A:tree_root:advance_expression")); }, nullptr },
		{ "a track of an unknown property", unsafe, [](CallList &p_l) { return track(p_l, "bezier", NodePath("A:speed")); }, nullptr },
		{ "a path out of the scene", unsafe, nullptr, sets("visibility_parent", NodePath("../../../../../../../..")) },
		{ "a path as a string", unsafe, nullptr, sets("visibility_parent", "..") },
		{ "metadata that the editor follows", unsafe, nullptr, sets("metadata/_custom_type_script", "uid://a") },
		{ "an expression that calls", unsafe, [](CallList &p_l) { return expression(p_l, "get_tree()"); }, nullptr },
		{ "an expression of an unusual type", unsafe, [](CallList &p_l) { return expression(p_l, StringName("get_tree()")); }, nullptr },
		{ "a file of the computer", unsafe, [](CallList &p_l) { return p_l.load("C:/a.tscn", "PackedScene"); }, nullptr },
		{ "a file outside the project", unsafe, [](CallList &p_l) { return p_l.load("user://a.tscn", "PackedScene"); }, nullptr },
		{ "a file above the project", unsafe, [](CallList &p_l) { return p_l.load("res://a/../../b.tscn", "PackedScene"); }, nullptr },
		{ "a file that is a script", unsafe, [](CallList &p_l) { return p_l.load("res://a.gd", "Texture2D"); }, nullptr },
		{ "a file of an unknown class", unsafe, [](CallList &p_l) { return p_l.load("res://a.tres", "Shader"); }, nullptr },
		{ "a connection to any method", unsafe, nullptr, [](CallList &p_l, uint32_t p_r, uint32_t p_n) { p_l.connect(p_n, "tree_entered", p_r, "queue_free"); } },
		{ "a connection with values", unsafe, nullptr, [](CallList &p_l, uint32_t p_r, uint32_t p_n) { Array a; a.push_back(1); p_l.connect(p_n, "tree_entered", p_r, "show", 2, p_l.value(a)); } },
		{ "a connection into another scene", unsafe, nullptr, [](CallList &p_l, uint32_t p_r, uint32_t p_n) { const uint32_t i = p_l.instance(p_l.pack(p_l.node("Node3D", "Kid")), "Kid"); p_l.add(p_n, i, p_r); p_l.connect(p_n, "tree_entered", i, "show"); } },
		{ "an exported node", unsafe, nullptr, [](CallList &p_l, uint32_t p_r, uint32_t p_n) { p_l.set(p_n, "visibility_parent", p_r); } },
		{ "a player above its scene", unsafe, [](CallList &p_l) { return p_l.pack(p_l.node("AnimationPlayer", "Player")); }, nullptr },
		{ "a value that no node uses", unsafe, [](CallList &p_l) { return with_table(p_l, [](Dictionary &r_d) { Array a; a.push_back(Callable()); r_d["variants"] = a; }); }, nullptr },
		{ "a node path of the table", unsafe, [](CallList &p_l) { return with_table(p_l, [](Dictionary &r_d) { Array a; a.push_back(NodePath("../A")); r_d["node_paths"] = a; }); }, nullptr },

		{ "a known script", wrapped, [](CallList &p_l) { return p_l.call(UINT32_MAX, "known_script", { p_l.value("performer") }); }, nullptr },
		{ "the text of a known script", wrapped, [](CallList &p_l) { return script(p_l, performer()); }, nullptr },
		{ "another known script", wrapped, [](CallList &p_l) { return p_l.call(UINT32_MAX, "known_script", { p_l.value("performer_idle") }); }, nullptr },
		{ "a known script on a node", wrapped, nullptr, [](CallList &p_l, uint32_t, uint32_t p_n) { p_l.set(p_n, "script", p_l.call(UINT32_MAX, "known_script", { p_l.value("performer") })); } },
		{ "an expression that reads", wrapped, [](CallList &p_l) { return expression(p_l, "not performing and not a or b_2"); }, nullptr },
		{ "an expression from its call", wrapped, [](CallList &p_l) { const uint32_t t = p_l.create(1, "AnimationNodeStateMachineTransition"); p_l.set(t, "advance_expression", p_l.call(UINT32_MAX, "safe_expression", { p_l.value("performing") })); return t; }, nullptr },
		{ "the node of an expression", wrapped, nullptr, adds("AnimationTree", "advance_expression_base_node", NodePath("..")) },
		{ "another scene", wrapped, [](CallList &p_l) { return p_l.load("res://a/b.tscn", "PackedScene"); }, nullptr },
		{ "another texture", wrapped, [](CallList &p_l) { return p_l.load("res://a.png", "Texture2D"); }, nullptr },
		{ "a scene that is loaded later", wrapped, nullptr, [](CallList &p_l, uint32_t p_r, uint32_t p_n) { const uint32_t i = p_l.instance(p_l.load("res://a.tscn", "PackedScene"), "Kid"); p_l.add(p_n, i, p_r); p_l.call(i, "set_scene_instance_load_placeholder", { p_l.value(true) }); } },
		{ "a connection to a listed method", wrapped, nullptr, [](CallList &p_l, uint32_t p_r, uint32_t p_n) { p_l.connect(p_n, "tree_entered", p_r, "hide"); } },
	};
	return all;
}

// A scene of listed classes, with something planted in it or not.
struct Case {
	int planted = -1;
	std::vector<int> around; // What holds it, from the inside out.
	std::vector<int> choices;
};
static uint32_t scene_of(CallList &p_l, const Case &p_c, const Planted *p_planted) {
	size_t next = 0;
	const auto choose = [&](int p_most) { return p_c.choices.empty() ? 0 : p_c.choices[next++ % p_c.choices.size()] % p_most; };
	const auto tree = [&](uint32_t p_value, const Planted *p_change) {
		const uint32_t root = p_l.node("Node3D", "Root");
		std::vector<uint32_t> nodes = { root };
		for (int i = choose(4) + 1; i > 0; i--) {
			const uint32_t parent = nodes[choose(nodes.size())];
			uint32_t n;
			switch (choose(5)) {
				case 0: {
					n = p_l.node("MeshInstance3D", "N" + std::to_string(i));
					const uint32_t mesh = p_l.create(1, "BoxMesh"), material = p_l.create(1, "StandardMaterial3D");
					p_l.set(material, "albedo_color", p_l.value(Color(1, 0, 0)));
					p_l.set(mesh, "material", material);
					p_l.set(n, "mesh", mesh);
					p_l.set(n, "surface_material_override/0", material);
				} break;
				case 1: {
					n = p_l.node("AnimationPlayer", "N" + std::to_string(i));
					const uint32_t library = p_l.create(1, "AnimationLibrary"), clips = p_l.value(Dictionary());
					p_l.call(clips, "set", { p_l.value(StringName("go")), track(p_l, "value", NodePath("A:position:x")) });
					p_l.set(library, "_data", clips);
					p_l.set(n, "libraries/", library);
					p_l.set(n, "root_node", p_l.value(NodePath("..")));
				} break;
				case 2: {
					n = p_l.instance(p_l.pack(p_l.node("OmniLight3D", "Light")), "N" + std::to_string(i));
				} break;
				default:
					n = p_l.node("Node3D", "N" + std::to_string(i));
					p_l.set(n, "visible", p_l.value(bool(choose(2))));
			}
			p_l.add(parent, n, root);
			if (choose(3) == 0) {
				p_l.set(n, "metadata/note", p_l.value("words"));
			}
			if (choose(5) > 1) {
				nodes.push_back(n);
			}
		}
		if (p_value) {
			p_l.set(nodes[choose(nodes.size())], "metadata/held", p_value);
		}
		if (p_change) {
			const uint32_t n = p_l.node("Node3D", "Changed");
			p_l.add(nodes[choose(nodes.size())], n, root);
			p_change->change(p_l, root, n);
		}
		return root;
	};
	uint32_t held = 0;
	const Planted *change = p_planted && p_planted->change ? p_planted : nullptr;
	if (p_planted && p_planted->value) {
		held = p_planted->value(p_l);
	} else if (!p_planted) {
		held = p_l.value(1);
	}
	for (const int around : p_c.around) {
		if (change || around == 4) {
			const uint32_t inner = tree(held, change);
			held = p_l.pack(inner);
			change = nullptr;
			continue;
		}
		const uint32_t what = held;
		switch (around) {
			case 0:
				held = p_l.value(Array());
				p_l.call(held, "push_back", { what });
				break;
			case 1:
				held = p_l.value(Dictionary());
				p_l.call(held, "set", { p_l.value("key"), what });
				break;
			case 2:
				held = p_l.value(Dictionary());
				p_l.call(held, "set", { what, p_l.value("value") });
				break;
			case 3: {
				const uint32_t below = p_l.create(1, "StandardMaterial3D");
				p_l.set(below, "metadata/held", what);
				held = p_l.create(1, "StandardMaterial3D");
				p_l.set(held, "next_pass", below);
			} break;
			default: {
				held = p_l.pack(tree(0, nullptr));
				p_l.set(held, "metadata/held", what);
			}
		}
	}
	return tree(held, change);
}
static Data list_of(const Case &p_c, const Planted *p_planted) {
	CallList l;
	const uint32_t root = scene_of(l, p_c, p_planted);
	return l.finish(root);
}
// The first thing that a profile lacks can be allowed by the next one, which then lacks something else.
static bool refused_for(const Result &p_r, Profile p_chosen, Profile p_needed) {
	for (const Profile named : PROFILES) {
		if (!profile_allows(p_chosen, named) && profile_allows(p_needed, named) && p_r.message.find(std::string(": needs the profile ") + profile_name(named) + "\n") != std::string::npos) {
			return p_r.refused();
		}
	}
	return false;
}
// Whether every profile does as it should with a call list, and with its scene.
static std::string wrong_with(const Data &p_list, Profile p_needed) {
	const Result scene = run(p_list), back = run(scene.out);
	if (!scene.made("RSCC") || !back.made("GTAP")) {
		std::ostringstream text;
		text << "unsafe: " << scene << " and " << back;
		return text.str();
	}
	for (const Profile profile : { Profile::SAFE, Profile::WRAPPED }) {
		const Result a = run(p_list, profile), b = run(scene.out, profile);
		const bool right = profile_allows(profile, p_needed) ? a.out == scene.out && b.out == back.out : refused_for(a, profile, p_needed) && refused_for(b, profile, p_needed);
		if (!right) {
			std::ostringstream text;
			text << profile_name(profile) << ": " << a << " and " << b;
			return text.str();
		}
	}
	return "";
}

TEST_CASE("profiles: each name stands for one profile, and no other name does") {
	for (const Profile profile : PROFILES) {
		Profile found = Profile::SAFE;
		CHECK(profile_from_name(profile_name(profile), found));
		CHECK((found == profile));
		CHECK(std::string(PROFILE_USAGE).find(profile_name(profile)) != std::string::npos);
	}
	for (const char *name : { "1", "2", "3", "Safe", "UNSAFE", "", " safe", "safe ", "saf", "all" }) {
		INFO(std::string(name));
		Profile found = Profile::SAFE;
		CHECK_FALSE(profile_from_name(name, found));
	}
}
TEST_CASE("profiles: what a profile lacks is refused, and the next that has it changes nothing") {
	for (const Planted &p : planted()) {
		const std::string wrong = wrong_with(list_of({ 0, {}, { 0 } }, &p), p.needed);
		INFO(std::string(p.name), ": ", wrong);
		CHECK(wrong.empty());
		if (!wrong.empty()) {
			return; // The rest takes a minute.
		}
	}
}
TEST_CASE("profiles: a refusal names the thing") {
	const auto refusal = [](const char *p_message, Profile p_profile, const std::function<void(CallList &, uint32_t)> &p_write) {
		CallList l;
		const uint32_t r = l.node("Node3D", "Root");
		p_write(l, r);
		const Result result = run(l.finish(r), p_profile);
		INFO(std::string(p_message), ": ", result);
		CHECK(result.refused());
		CHECK(result.message == std::string("call list: refused ") + p_message + "\n");
	};
	refusal("class HTTPRequest: needs the profile unsafe", Profile::WRAPPED, [](CallList &p_l, uint32_t p_r) { p_l.add(p_r, p_l.node("HTTPRequest", "A"), p_r); });
	refusal("property speed: needs the profile unsafe", Profile::SAFE, [](CallList &p_l, uint32_t p_r) { p_l.set(p_r, "speed", p_l.value(1)); });
	refusal("call load: needs the profile wrapped", Profile::SAFE, [](CallList &p_l, uint32_t) { p_l.load("res://a.tscn", "PackedScene"); });
	refusal("call known_script: needs the profile wrapped", Profile::SAFE, [](CallList &p_l, uint32_t) { p_l.call(UINT32_MAX, "known_script", { p_l.value("performer") }); });
	refusal("class GDScript: needs the profile wrapped", Profile::SAFE, [](CallList &p_l, uint32_t p_r) { p_l.set(p_r, "metadata/s", script(p_l, performer())); });
	refusal("file user://a.tscn: needs the profile unsafe", Profile::WRAPPED, [](CallList &p_l, uint32_t p_r) { p_l.set(p_r, "metadata/s", p_l.load("user://a.tscn", "PackedScene")); });
}
TEST_CASE("profiles: the UID of a file is left out") {
	const auto list = [](bool p_uid, const char *p_path) {
		CallList l;
		const uint32_t r = l.node("Node3D", "Root");
		l.set(r, "metadata/a", p_uid ? l.load(p_path, "PackedScene", 7) : l.load(p_path, "PackedScene"));
		return l.finish(r);
	};
	const char *path = "res://a.tscn";
	const Result with = run(list(true, path)), without = run(list(false, path));
	REQUIRE(with.made("RSCC"));
	REQUIRE(without.made("RSCC"));
	CHECK((with.out != without.out)); // The widest profile keeps it.
	CHECK((run(with.out).out != run(without.out).out));
	const Result scene = run(list(true, path), Profile::WRAPPED), back = run(with.out, Profile::WRAPPED);
	CHECK((scene.out == without.out));
	CHECK((back.out == run(without.out).out));
	CHECK(scene.message == "call list: left out the UID of res://a.tscn\n");
	CHECK(back.message == "scene: left out the UID of res://a.tscn\n");
	CHECK(run(list(true, path), Profile::SAFE).refused());
	CHECK(run(with.out, Profile::SAFE).refused());
	CHECK(run(list(true, "user://a.tscn"), Profile::WRAPPED).refused()); // The path is still looked at.
}
TEST_CASE("profiles: the calls of this program refuse the same on every profile") {
	for (const Profile profile : { Profile::WRAPPED, Profile::UNSAFE }) {
		for (const auto &[maker, argument] : { std::pair<const char *, const char *>{ "known_script", "other" }, { "safe_expression", "quit()" }, { "safe_expression", "a b" }, { "safe_expression", "a and" }, { "safe_expression", "not" }, { "safe_expression", "A" }, { "safe_expression", "a.b" } }) {
			CallList l;
			const uint32_t r = l.node("Node3D", "Root");
			l.call(UINT32_MAX, maker, { l.value(argument) });
			const Result result = run(l.finish(r), profile);
			INFO(std::string(maker), " ", std::string(argument), ": ", result);
			CHECK(result.refused());
			CHECK(result.message.find(std::string("refused call ") + maker) != std::string::npos);
		}
	}
}
TEST_CASE("profiles: a character of the Atelier editor needs the profile wrapped") {
	for (const char *name : { "small", "performer" }) { // From an early and from a recent version of the editor.
		const std::string wrong = wrong_with(load(folder() + "/gold/" + name + ".gdcalls"), Profile::WRAPPED);
		INFO(std::string(name), ": ", wrong);
		CHECK(wrong.empty());
	}
}
static Case anywhere(witness::RNG &p_g, const witness::Level &) {
	Case c;
	c.planted = p_g.int_range(0, planted().size() - 1);
	for (int i = p_g.int_range(0, 6); i > 0; i--) {
		c.around.push_back(p_g.int_range(0, 5));
	}
	for (int i = 0; i < 40; i++) {
		c.choices.push_back(p_g.int_range(0, 59));
	}
	return c;
}
static void show_case(std::ostream &p_o, const Case &p_c) {
	const Planted &p = planted()[p_c.planted];
	p_o << p.name << " in";
	for (const int around : p_c.around) {
		p_o << " " << around;
	}
	p_o << ": " << wrong_with(list_of(p_c, &p), p.needed) << "; without it: " << wrong_with(list_of(p_c, nullptr), Profile::SAFE);
}
static std::vector<Case> smaller_case(const Case &p_c) {
	std::vector<Case> out;
	for (size_t i = 0; i < p_c.around.size(); i++) {
		Case c = p_c;
		c.around.erase(c.around.begin() + i);
		out.push_back(c);
	}
	return out;
}
TEST_CASE("profiles: what a profile lacks is refused at any depth") {
	HOLDS(search<Case>("planted", anywhere, [](const Case &p_c) { return wrong_with(list_of(p_c, &planted()[p_c.planted]), planted()[p_c.planted].needed).empty(); }, show_case, 100, smaller_case));
}
TEST_CASE("profiles: a scene of listed things is the same in all of them") {
	HOLDS(search<Case>("listed", anywhere, [](const Case &p_c) { return wrong_with(list_of(p_c, nullptr), Profile::SAFE).empty(); }, show_case, 100, smaller_case));
}
TEST_CASE("profiles: random scenes that one accepts are the same in the next, but for UIDs") {
	HOLDS(search<Model>("ordered", model, [](const Model &p_m) {
		const Data list = calls(p_m), without = calls(p_m, false);
		const std::pair<Data, Data> inputs[] = { { list, without }, { run(list).out, run(without).out } };
		for (const auto &[input, without_uids] : inputs) {
			Result before = run(input, Profile::SAFE);
			for (const Profile profile : { Profile::WRAPPED, Profile::UNSAFE }) {
				const Result r = run(profile == Profile::UNSAFE ? without_uids : input, profile);
				if ((!before.refused() && r.out != before.out) || (r.refused() && r.message.find("needs the profile") == std::string::npos)) {
					return false;
				}
				before = r;
			}
		}
		return true; }, show, 50, smaller));
}

int main(int argc, char **argv) {
	return run_tests(argc, argv);
}
