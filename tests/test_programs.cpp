// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-License-Identifier: MIT
// Runs the finished programs: the guest in qemu, and the host with the guest translated into it. GUEST names the guest,
// HOST the host's command and GDSCRIPT tools/calls_to_gdscript.py. Textures need a GPU and are not tested here.
#include "model.h"

#include <sstream>

static std::vector<std::string> words(const char *p_name) {
	const char *value = getenv(p_name);
	if (!value || !*value) {
		fprintf(stderr, "%s is not set\n", p_name);
		_exit(64);
	}
	std::istringstream text(value);
	std::vector<std::string> all;
	for (std::string word; text >> word;) {
		all.push_back(word);
	}
	return all;
}
static Result execute(const std::vector<std::string> &p_command, const Data &p_input) {
	FILE *in = tmpfile(), *out = tmpfile();
	fwrite(p_input.data(), 1, p_input.size(), in);
	fflush(in);
	rewind(in);
	Result r = child([&](const auto &) {
		dup2(fileno(in), 0);
		dup2(fileno(out), 1);
		std::vector<char *> arguments;
		for (const std::string &a : p_command) {
			arguments.push_back(const_cast<char *>(a.c_str()));
		}
		arguments.push_back(nullptr);
		execvp(arguments[0], arguments.data());
		perror(arguments[0]);
		_exit(127);
	});
	r.out = contents(out);
	fclose(in);
	fclose(out);
	return r;
}
static Result guest_with(const std::vector<std::string> &p_options, const Data &p_input) {
	std::vector<std::string> command = { "qemu-riscv64", words("GUEST")[0] };
	command.insert(command.end(), p_options.begin(), p_options.end());
	return execute(command, p_input);
}
static Result guest(const Data &p_input) {
	return guest_with({ PROFILE_OPTION, profile_name(Profile::UNSAFE) }, p_input);
}
static Result host_with(const std::vector<std::string> &p_options, const Data &p_input) {
	std::vector<std::string> command = words("HOST");
	command.insert(command.end(), p_options.begin(), p_options.end());
	command.push_back(words("GUEST")[0]);
	return execute(command, p_input);
}
static Result host(const Data &p_input) {
	return host_with({}, p_input);
}
static Data calls() {
	return load(folder() + "/gold/small.gdcalls");
}
static bool holds_text(const Data &p_d, const std::string &p_text) {
	return std::search(p_d.begin(), p_d.end(), p_text.begin(), p_text.end()) != p_d.end();
}
static Data renamed(Data p_d) {
	const std::string word = "performing";
	const auto at = std::search(p_d.begin(), p_d.end(), word.begin(), word.end());
	if (at != p_d.end()) {
		*at = 'P';
	}
	return p_d;
}
static Data shortened(Data p_d, size_t p_by) {
	p_d.resize(p_d.size() - p_by);
	return p_d;
}

static void small_scene(Result (*p_program)(const Data &)) {
	const Result scene = p_program(calls()), back = p_program(scene.out), again = p_program(back.out);
	INFO("scene: ", scene);
	INFO("calls: ", back);
	INFO("again: ", again);
	CHECK(scene.made("RSCC"));
	CHECK(scene.out == load(folder() + "/gold/small.scn"));
	CHECK(back.made("GTAP"));
	CHECK(again.out == scene.out);
	for (const Result &r : { scene, back, again }) {
		CHECK(r.message.empty());
	}
}
TEST_CASE("guest: the small scene is the expected one, and comes back the same") {
	small_scene(guest);
}
TEST_CASE("host: the small scene is the expected one, and comes back the same") {
	small_scene(host);
}

TEST_CASE("guest: a changed or cut-off input does not give the same scene") {
	const Data scene = guest(calls()).out, back = guest(scene).out;
	for (const Data &d : { calls(), back }) {
		REQUIRE(renamed(d) != d);
		const Result r = guest(renamed(d));
		INFO(r);
		CHECK(r.made("RSCC"));
		CHECK(r.out != scene);
	}
	for (const Data &d : { shortened(calls(), 8), shortened(scene, 200) }) {
		const Result r = guest(d);
		INFO(r);
		CHECK(r.refused());
	}
}
TEST_CASE("guest: calls made from a scene can be written as GDScript") {
	const Data back = guest(guest(calls()).out).out;
	const Result r = execute({ "python3", words("GDSCRIPT")[0] }, back);
	INFO(r);
	CHECK(r.code == 0);
	CHECK((holds_text(r.out, ".set(\"advance_expression\", \"performing\")") || holds_text(r.out, ".advance_expression = \"performing\"")));
	const Result other = execute({ "python3", words("GDSCRIPT")[0] }, renamed(back));
	INFO(other);
	CHECK(other.code == 0);
	CHECK(other.out != r.out);
	CHECK(holds_text(other.out, "Performing"));
}
TEST_CASE("guest: calls for parts of other scenes can be written as GDScript") {
	const struct {
		const char *name;
		std::vector<std::string> parts;
	} all[] = {
		{ "instances", { "load(\"res://child.tscn\")", ".instantiate(1)", ".move_child(", ".set_editable_instance(", ".bindv([1, \"two\"])", ".unbind(1)", ".connect(&\"timeout\"" } },
		{ "inherited", { "= inherit(", ".get_node(^\"A\")", ".set_scene_instance_load_placeholder(true)" } },
		{ "exported-nodes", { "\"target\"", "Array([], 24, \"Node\", null)" } },
		{ "packed-scenes", { "\"wait_time\", 9.0", ".pack(" } },
	};
	for (const auto &scene : all) {
		const Result r = execute({ "python3", words("GDSCRIPT")[0] }, guest(load(folder() + "/gold/" + scene.name + ".scn")).out);
		INFO(std::string(scene.name), ": ", r);
		CHECK(r.code == 0);
		for (const std::string &part : scene.parts) {
			INFO(part);
			CHECK(holds_text(r.out, part));
		}
	}
}
TEST_CASE("guest: names in a call list do not become other code") {
	const auto refused = [](const std::string &p_name, const std::function<void(CallList &, uint32_t)> &p_write) {
		CallList l;
		const uint32_t r = l.node("Node3D", "Root");
		p_write(l, r);
		const Result result = execute({ "python3", words("GDSCRIPT")[0] }, l.finish(r));
		INFO(p_name, ": ", result);
		CHECK(result.code == 1);
		CHECK(result.out.empty());
	};
	for (const char *name : { "A B", "A.b", "A\nB", "A(", "", "9A", "\xc3\x84" }) {
		refused(name, [&](CallList &p_l, uint32_t) { p_l.create(0, name); });
		refused(name, [&](CallList &p_l, uint32_t p_r) { p_l.call(p_r, name, {}); });
		refused(name, [&](CallList &p_l, uint32_t) { p_l.call(UINT32_MAX, name, {}); });
	}
	refused("a method of no call list", [](CallList &p_l, uint32_t p_r) { p_l.call(p_r, "free", {}); });
	refused("a function of no call list", [](CallList &p_l, uint32_t) { p_l.call(UINT32_MAX, "print", {}); });
	CallList l;
	const uint32_t r = l.node("Node3D", "Root");
	for (const char *name : { "a b", "a\nb", "a\"b", "\xc3\xa4" }) {
		l.set(r, name, l.value(1));
	}
	const Result result = execute({ "python3", words("GDSCRIPT")[0] }, l.finish(r));
	INFO(result);
	for (const char *name : { "\"a b\"", "\"a\\nb\"", "\"a\\\"b\"", "\"\xc3\xa4\"" }) {
		CHECK(holds_text(result.out, std::string(".set(") + name + ", 1)"));
	}
}

static void profiles(Result (*p_program)(const std::vector<std::string> &, const Data &)) {
	const Data scene = p_program({ PROFILE_OPTION, "unsafe" }, calls()).out;
	for (const Profile profile : PROFILES) {
		for (const Data &input : { calls(), scene }) {
			const Result r = p_program({ PROFILE_OPTION, profile_name(profile) }, input);
			INFO(std::string(profile_name(profile)), ": ", r);
			CHECK(r.code == (profile_allows(profile, Profile::WRAPPED) ? 0 : 65));
			CHECK(r.out.empty() == !profile_allows(profile, Profile::WRAPPED));
		}
	}
}
static void wrong_profiles(Result (*p_program)(const std::vector<std::string> &, const Data &)) {
	const std::string option = PROFILE_OPTION;
	const std::vector<std::vector<std::string>> all = { { option, "1" }, { option, "Safe" }, { option, "" }, { option, "other" }, { option + "=safe" }, { option + "s", "safe" } };
	for (const std::vector<std::string> &options : all) {
		const Result r = p_program(options, calls());
		INFO(options.back(), ": ", r);
		CHECK(r.code == 64);
		CHECK(r.out.empty());
		for (const Profile profile : PROFILES) {
			CHECK(r.message.find(profile_name(profile)) != std::string::npos);
		}
	}
}
TEST_CASE("guest: every profile has a name, and no other name is taken") {
	profiles(guest_with);
	wrong_profiles(guest_with);
	const Result none = guest_with({}, calls());
	INFO(none);
	CHECK(none.code == 64);
}
TEST_CASE("host: another name than that of a profile is refused") {
	wrong_profiles(host_with);
	std::vector<std::string> command = words("HOST");
	command.push_back(PROFILE_OPTION);
	const Result missing = execute(command, calls());
	INFO(missing);
	CHECK(missing.code == 64);
}
TEST_CASE("host: the guest gets the profile") {
	profiles(host_with);
}
TEST_CASE("host: another guest is refused, not interpreted") {
	Data elf = load(words("GUEST")[0]);
	REQUIRE(elf.size() > 2 << 20);
	elf[elf.size() / 2] ^= 1; // The host checks the code, which not every linker puts at the start.
	char name[] = "/tmp/guest-XXXXXX";
	FILE *f = fdopen(mkstemp(name), "wb");
	fwrite(elf.data(), 1, elf.size(), f);
	fclose(f);
	std::vector<std::string> command = words("HOST");
	command.push_back(name);
	const Result r = execute(command, calls());
	remove(name);
	INFO(r);
	CHECK(r.code != 0);
	CHECK(r.out.empty());
	CHECK(r.message.find("was built for another version") != std::string::npos);
}
TEST_CASE("host: every generated scene gives the guest's bytes, both ways") {
	HOLDS(search<Model>("host and guest agree", model, [](const Model &p_m) {
		const Data list = calls(p_m);
		const Result scene = guest(list), other = host(list);
		if (!scene.made("RSCC") || other.code != 0 || other.out != scene.out){ return false;
}
		const Result back = guest(scene.out), again = host(scene.out);
		return back.made("GTAP") && again.code == 0 && again.out == back.out; }, show, 20, smaller));
}

int main(int argc, char **argv) {
	return run_tests(argc, argv);
}
