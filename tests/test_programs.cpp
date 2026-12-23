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
static Result guest(const Data &p_input) {
	return execute({ "qemu-riscv64", words("GUEST")[0] }, p_input);
}
static Result host(const Data &p_input) {
	std::vector<std::string> command = words("HOST");
	command.push_back(words("GUEST")[0]);
	return execute(command, p_input);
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
