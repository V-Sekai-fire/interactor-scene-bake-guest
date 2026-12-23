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

#include <string>
#include <vector>

using Data = std::vector<uint8_t>;
struct Result {
	int code = 0; // The exit code, or minus the signal that ended it.
	long memory = 0; // KiB
	Data out;
	std::string message;
	bool made(const char *magic) const { return code == 0 && out.size() > 4 && !memcmp(out.data(), magic, 4); }
	bool refused() const { return code == 65 && out.empty() && (message.rfind("call list: ", 0) == 0 || message.rfind("scene: ", 0) == 0 || message.find("\ncall list: ") != std::string::npos || message.find("\nscene: ") != std::string::npos); }
};
inline std::ostream &operator<<(std::ostream &o, const Result &r) {
	return o << "exit " << r.code << ", " << r.out.size() << " bytes, " << r.memory << " KiB: " << (r.message.size() > 600 ? r.message.substr(0, 250) + " ... " + r.message.substr(r.message.size() - 300) : r.message);
}

constexpr size_t ROOM = 64 << 20;
template <class Body>
Result child(const Body &body) {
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
		body([&](const uint8_t *p, size_t n) {
			if (n > ROOM - 8) {
				abort();
			}
			memcpy(shared + 8, p, n);
			size = n;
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
inline Result run(const Data &input) {
	return child([&](const auto &give) {
		Bytes bytes;
		bytes.resize(input.size());
		memcpy(bytes.ptr(), input.data(), input.size());
		const Bytes &out = convert(bytes);
		give(out.ptr(), out.size());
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
	void u32(uint32_t v) {
		for (int i = 0; i < 4; i++) {
			out.push_back(v >> (8 * i));
		}
	}
	void raw(const uint8_t *p, size_t n) {
		out.insert(out.end(), p, p + n);
		while (out.size() % 4) {
			out.push_back(0);
		}
	}
	void text(const std::string &s) {
		u32(s.size());
		raw((const uint8_t *)s.data(), s.size());
	}
	uint32_t value(const Variant &v) {
		int n = 0;
		encode_variant(v, nullptr, n, false);
		Data d(n);
		encode_variant(v, d.data(), n, false);
		count++;
		u32(17);
		u32(registers);
		u32(n);
		raw(d.data(), n);
		return registers++;
	}
	uint32_t create(uint32_t kind, const std::string &type) {
		count++;
		u32(32);
		u32(registers);
		u32(kind);
		text(type);
		return registers++;
	}
	void set(uint32_t on, const std::string &name, uint32_t v) {
		count++;
		u32(46);
		u32(on);
		text(name);
		u32(v);
	}
	uint32_t get(uint32_t on, const std::string &name) {
		count++;
		u32(45);
		u32(registers);
		u32(on);
		text(name);
		return registers++;
	}
	uint32_t call(uint32_t on, const std::string &method, const std::vector<uint32_t> &arguments) {
		count++;
		u32(1);
		u32(registers);
		u32(on);
		text(method);
		u32(arguments.size());
		for (uint32_t a : arguments) {
			u32(a);
		}
		return registers++;
	}
	void add(uint32_t parent, uint32_t node, uint32_t root) {
		call(parent, "add_child", { node });
		set(node, "owner", root);
	}
	Data finish(uint32_t root) {
		count++;
		u32(32);
		u32(0);
		u32(1);
		text("PackedScene");
		call(0, "pack", { root });
		return done();
	}
	Data done() {
		for (int i = 0; i < 4; i++) {
			out[8 + i] = count >> (8 * i);
			out[12 + i] = registers >> (8 * i);
		}
		return out;
	}
	uint32_t node(const std::string &type, const std::string &name) {
		const uint32_t n = create(0, type);
		set(n, "name", value(String::utf8(name.c_str())));
		return n;
	}
};

inline int scale() {
	const char *v = getenv("TEST_CASES");
	return v ? atoi(v) : 100;
}
template <class T>
witness::Trial search(const char *name, witness::Generator<T> generator, std::function<bool(const T &)> predicate, std::function<void(std::ostream &, const T &)> print, int percent = 100, witness::Shrinker<T> shrink = &witness::no_shrink<T>) {
	const int n = MAX(1, scale() * percent / 100);
	const witness::Level ladder[2] = { { 0, 0, 6, n }, { 1, 0, 20, n } };
	return witness::resolve_with_ladder<T>(name, ladder, generator, predicate, shrink, print);
}
#define HOLDS(m_trial) \
	do { \
		const witness::Trial trial = m_trial; \
		INFO(trial.message); \
		CHECK(trial.outcome != witness::Outcome::FOUND); \
	} while (0)
#define REACHED(m_trial) \
	do { \
		const witness::Trial trial = m_trial; \
		INFO(trial.message); \
		CHECK(trial.outcome == witness::Outcome::FOUND); \
	} while (0)

inline Data contents(FILE *f) {
	Data d;
	rewind(f);
	uint8_t piece[65536];
	for (size_t n; (n = fread(piece, 1, sizeof(piece), f)) > 0;) {
		d.insert(d.end(), piece, piece + n);
	}
	return d;
}
inline Data load(const std::string &path) {
	FILE *f = fopen(path.c_str(), "rb");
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

inline int run_tests(int argc, char **argv) {
	start_godot();
	doctest::Context context(argc, argv);
	const int code = context.run();
	fflush(stdout);
	_exit(code); // Godot was never meant to be taken down here, and says so at length.
}
