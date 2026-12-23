// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-License-Identifier: MIT
// Runs the finished programs: the guest in qemu, and the host with the guest translated into it. GUEST names the guest,
// HOST the host's command and GDSCRIPT tools/calls_to_gdscript.py. Textures need a GPU and are not tested here.
#include "model.h"

#include <sstream>

static std::vector<std::string> words(const char *name) {
	const char *value = getenv(name);
	if (!value || !*value) {
		fprintf(stderr, "%s is not set\n", name);
		_exit(64);
	}
	std::istringstream text(value);
	std::vector<std::string> all;
	for (std::string word; text >> word;) {
		all.push_back(word);
	}
	return all;
}
static Result execute(const std::vector<std::string> &command, const Data &input) {
	FILE *in = tmpfile(), *out = tmpfile();
	fwrite(input.data(), 1, input.size(), in);
	fflush(in);
	rewind(in);
	Result r = child([&](const auto &) {
		dup2(fileno(in), 0);
		dup2(fileno(out), 1);
		std::vector<char *> arguments;
		for (const std::string &a : command) {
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
static Result guest(const Data &input) {
	return execute({ "qemu-riscv64", words("GUEST")[0] }, input);
}
static Result host(const Data &input) {
	std::vector<std::string> command = words("HOST");
	command.push_back(words("GUEST")[0]);
	return execute(command, input);
}
static Data calls() {
	return load(folder() + "/gold/small.gdcalls");
}
static bool holds_text(const Data &d, const std::string &text) {
	return std::search(d.begin(), d.end(), text.begin(), text.end()) != d.end();
}
static Data renamed(Data d) {
	const std::string word = "performing";
	const auto at = std::search(d.begin(), d.end(), word.begin(), word.end());
	if (at != d.end()) {
		*at = 'P';
	}
	return d;
}
static Data shortened(Data d, size_t by) {
	d.resize(d.size() - by);
	return d;
}

static void small_scene(Result (*program)(const Data &)) {
	const Result scene = program(calls()), back = program(scene.out), again = program(back.out);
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
TEST_CASE("host: another guest is refused, not interpreted") {
	Data elf = load(words("GUEST")[0]);
	REQUIRE(elf.size() > 2 << 20);
	elf[1 << 20] ^= 1;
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
	HOLDS(search<Model>("host and guest agree", model, [](const Model &m) {
		const Data list = calls(m);
		const Result scene = guest(list), other = host(list);
		if (!scene.made("RSCC") || other.code != 0 || other.out != scene.out){ return false;
}
		const Result back = guest(scene.out), again = host(scene.out);
		return back.made("GTAP") && again.code == 0 && again.out == back.out; }, show, 20, smaller));
}

int main(int argc, char **argv) {
	return run_tests(argc, argv);
}
