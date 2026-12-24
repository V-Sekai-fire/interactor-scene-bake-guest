#pragma once

// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-License-Identifier: MIT
// Runs the guest's two converters in a child process each, and writes call lists from the description in docs/how-it-works.md of them.
#include "convert.h"
#define DOCTEST_CONFIG_IMPLEMENT
#define DOCTEST_CONFIG_NO_EXCEPTIONS_BUT_WITH_ALL_ASSERTS
#include "witness/doctest.h"

#include <fcntl.h>
#include <sys/resource.h>
#include <sys/wait.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

using Data = std::vector<uint8_t>;
struct Result {
	int code = 0; // The exit code, or minus the signal that ended it.
	long memory = 0; // KiB
	Data out;
	std::string message;
	bool made(const char *p_magic) const { return code == 0 && out.size() > 4 && !memcmp(out.data(), p_magic, 4); }
	bool refused() const { return code == 65 && out.empty() && (message.rfind("call list: ", 0) == 0 || message.rfind("scene: ", 0) == 0 || message.find("\ncall list: ") != std::string::npos || message.find("\nscene: ") != std::string::npos); }
};
inline std::ostream &operator<<(std::ostream &p_o, const Result &p_r) {
	return p_o << "exit " << p_r.code << ", " << p_r.out.size() << " bytes, " << p_r.memory << " KiB: " << (p_r.message.size() > 600 ? p_r.message.substr(0, 250) + " ... " + p_r.message.substr(p_r.message.size() - 300) : p_r.message);
}

constexpr size_t ROOM = 64 << 20;
template <class Body>
Result child(const Body &p_body) {
	static uint8_t *shared = (uint8_t *)mmap(nullptr, ROOM, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
	uint64_t &size = *(uint64_t *)shared;
	size = 0;
	int pipes[2];
	if (pipe(pipes)) {
		abort();
	}
	const pid_t pid = fork();
	if (pid == 0) {
		close(pipes[0]);
		dup2(pipes[1], 2);
		alarm(20);
		p_body([&](const uint8_t *p_p, size_t p_n) {
			if (p_n > ROOM - 8) {
				abort();
			}
			memcpy(shared + 8, p_p, p_n);
			size = p_n;
		});
		fflush(stderr);
		_exit(0);
	}
	close(pipes[1]);
	Result r;
	char text[4096];
	for (ssize_t n; (n = read(pipes[0], text, sizeof(text))) > 0;) {
		if (r.message.size() < 65536) {
			r.message.append(text, n);
		}
	}
	close(pipes[0]);
	int status = 0;
	rusage use{};
	wait4(pid, &status, 0, &use);
	r.code = WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status);
	r.memory = use.ru_maxrss;
	r.out.assign(shared + 8, shared + 8 + size);
	return r;
}
inline Result run(const Data &p_input, Profile p_profile = Profile::UNSAFE) {
	return child([&](const auto &p_give) {
		Bytes bytes;
		bytes.resize(p_input.size());
		memcpy(bytes.ptr(), p_input.data(), p_input.size());
		const Bytes &out = convert(bytes, p_profile);
		p_give(out.ptr(), out.size());
	});
}

// A call list, written from docs/how-it-works.md and sharing nothing with the player.
struct CallList {
	Data out;
	uint32_t count = 0, registers = 1;
	CallList() {
		for (uint32_t v : { 0x50415447u, 1u, 0u, 0u }) {
			u32(v);
		}
	}
	void u32(uint32_t p_v) {
		for (int i = 0; i < 4; i++) {
			out.push_back(p_v >> (8 * i));
		}
	}
	void raw(const uint8_t *p_p, size_t p_n) {
		out.insert(out.end(), p_p, p_p + p_n);
		while (out.size() % 4) {
			out.push_back(0);
		}
	}
	void text(const std::string &p_s) {
		u32(p_s.size());
		raw((const uint8_t *)p_s.data(), p_s.size());
	}
	uint32_t value(const Variant &p_v) {
		int n = 0;
		encode_variant(p_v, nullptr, n, false);
		Data d(n);
		encode_variant(p_v, d.data(), n, false);
		count++;
		u32(17);
		u32(registers);
		u32(n);
		raw(d.data(), n);
		return registers++;
	}
	uint32_t create(uint32_t p_kind, const std::string &p_type) {
		count++;
		u32(32);
		u32(registers);
		u32(p_kind);
		text(p_type);
		return registers++;
	}
	void set(uint32_t p_on, const std::string &p_name, uint32_t p_v) {
		count++;
		u32(46);
		u32(p_on);
		text(p_name);
		u32(p_v);
	}
	uint32_t get(uint32_t p_on, const std::string &p_name) {
		count++;
		u32(45);
		u32(registers);
		u32(p_on);
		text(p_name);
		return registers++;
	}
	uint32_t call(uint32_t p_on, const std::string &p_method, const std::vector<uint32_t> &p_arguments) {
		count++;
		u32(1);
		u32(registers);
		u32(p_on);
		text(p_method);
		u32(p_arguments.size());
		for (uint32_t a : p_arguments) {
			u32(a);
		}
		return registers++;
	}
	uint32_t load(const std::string &p_path, const std::string &p_type, int64_t p_uid = -1) {
		std::vector<uint32_t> a = { value(String(p_path.c_str())), value(String(p_type.c_str())) };
		if (p_uid >= 0) {
			a.push_back(value(p_uid));
		}
		return call(UINT32_MAX, "load", a);
	}
	uint32_t instance(uint32_t p_scene, const std::string &p_name, int p_state = 1) {
		const uint32_t n = call(p_scene, "instantiate", { value(p_state) });
		set(n, "name", value(String::utf8(p_name.c_str())));
		return n;
	}
	uint32_t inside(uint32_t p_root, const std::string &p_path) { return call(p_root, "get_node", { value(NodePath(p_path.c_str())) }); }
	void connect(uint32_t p_from, const std::string &p_signal, uint32_t p_to, const std::string &p_method, int p_flags = 2, uint32_t p_binds = 0, int p_unbinds = 0) {
		uint32_t c = call(UINT32_MAX, "Callable", { p_to, value(StringName(p_method.c_str())) });
		if (p_binds) {
			c = call(c, "bindv", { p_binds });
		}
		if (p_unbinds) {
			c = call(c, "unbind", { value(p_unbinds) });
		}
		call(p_from, "connect", { value(StringName(p_signal.c_str())), c, value(p_flags) });
	}
	uint32_t pack(uint32_t p_root) {
		const uint32_t scene = create(1, "PackedScene");
		call(scene, "pack", { p_root });
		return scene;
	}
	void add(uint32_t p_parent, uint32_t p_node, uint32_t p_root) {
		call(p_parent, "add_child", { p_node });
		set(p_node, "owner", p_root);
	}
	Data finish(uint32_t p_root) {
		count++;
		u32(32);
		u32(0);
		u32(1);
		text("PackedScene");
		call(0, "pack", { p_root });
		return done();
	}
	Data done() {
		for (int i = 0; i < 4; i++) {
			out[8 + i] = count >> (8 * i);
			out[12 + i] = registers >> (8 * i);
		}
		return out;
	}
	uint32_t node(const std::string &p_type, const std::string &p_name) {
		const uint32_t n = create(0, p_type);
		set(n, "name", value(String::utf8(p_name.c_str())));
		return n;
	}
};

inline int scale() {
	const char *v = getenv("TEST_CASES");
	return v ? atoi(v) : 100;
}
template <class T>
witness::Trial search(const char *p_name, witness::Generator<T> p_generator, std::function<bool(const T &)> p_predicate, std::function<void(std::ostream &, const T &)> p_print, int p_percent = 100, witness::Shrinker<T> p_shrink = &witness::no_shrink<T>) {
	const int n = MAX(1, scale() * p_percent / 100);
	const witness::Level ladder[2] = { { 0, 0, 6, n }, { 1, 0, 20, n } };
	return witness::resolve_with_ladder<T>(p_name, ladder, p_generator, p_predicate, p_shrink, p_print);
}
#define HOLDS(m_trial) \
	do { \
		const witness::Trial trial = m_trial; \
		INFO(trial.message); \
		CHECK(trial.outcome != witness::Outcome::FOUND); \
	} while (false)
#define REACHED(m_trial) \
	do { \
		const witness::Trial trial = m_trial; \
		INFO(trial.message); \
		CHECK(trial.outcome == witness::Outcome::FOUND); \
	} while (false)

inline Data contents(FILE *p_f) {
	Data d;
	rewind(p_f);
	uint8_t piece[65536];
	for (size_t n; (n = fread(piece, 1, sizeof(piece), p_f)) > 0;) {
		d.insert(d.end(), piece, piece + n);
	}
	return d;
}
inline Data load(const std::string &p_path) {
	FILE *f = fopen(p_path.c_str(), "rb");
	if (!f) {
		return {};
	}
	const Data d = contents(f);
	fclose(f);
	return d;
}
inline std::string folder() {
	const char *v = getenv("TESTS");
	return v ? v : TESTS;
}

inline int run_tests(int p_argc, char **p_argv) {
	start_godot();
	doctest::Context context(p_argc, p_argv);
	const int code = context.run();
	fflush(stdout);
	_exit(code); // Godot was never meant to be taken down here, and says so at length.
}
