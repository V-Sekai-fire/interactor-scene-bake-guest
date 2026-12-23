// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-License-Identifier: MIT
// Writes the guest as C, which is then compiled into the host: scene-translate guest.elf folder parts
// libriscv writes one file. It is cut into parts here, so that they compile at the same time.
#include "options.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>

static void replace(std::string &p_text, const std::string &p_from, const std::string &p_to) {
	size_t found = 0;
	std::string out;
	size_t at = 0;
	for (size_t next; (next = p_text.find(p_from, at)) != std::string::npos; at = next + p_from.size(), found++) {
		out.append(p_text, at, next - at).append(p_to);
	}
	if (!found) {
		throw std::runtime_error("libriscv's code has no \"" + p_from + "\"");
	}
	p_text = out.append(p_text, at);
}
static size_t find(const std::string &p_text, const std::string &p_what, size_t p_from = 0) {
	const size_t at = p_text.find(p_what, p_from);
	if (at == std::string::npos) {
		throw std::runtime_error("libriscv's code has no \"" + p_what + "\"");
	}
	return at;
}

int main(int argc, char **argv) {
	if (argc != 4) {
		return 64;
	}
	try {
		std::ifstream file(argv[1], std::ios::binary);
		const std::vector<uint8_t> program{ std::istreambuf_iterator<char>(file), {} };
		std::string code;
		riscv::MachineOptions<riscv::RISCV64> options = machine_options();
		options.translate_enabled = true;
		riscv::MachineTranslationEmbeddableCodeOptions embed;
		embed.result_c99 = &code;
		options.cross_compile.push_back(embed);
		Machine machine{ program, options };

		replace(code, "static ReturnValues f_", "ReturnValues f_");
		const std::string define = "\nReturnValues f_";
		const size_t functions = find(code, define) + 1, table = find(code, "\nstruct Mappings {") + 1;
		std::string shared = code.substr(0, functions);
		replace(shared, "VISIBLE const", "static const");
		replace(shared, "#ifdef EMBEDDABLE_CODE\nstatic\n#else\nextern VISIBLE\n#endif\nvoid init(", "void INIT(");
		// Where each function starts. Any part may call any function, so each gets all the declarations.
		std::vector<size_t> starts;
		std::string names, declare, call;
		for (size_t i = functions - 1; (i = code.find(define, i)) < table; i++) {
			const size_t open = code.find('(', i);
			if (code.compare(open, 14, "(CPU* RESTRICT")) {
				continue;
			}
			starts.push_back(i + 1);
			names += code.substr(i + 1, open - i - 1) + "(CPU*, uint64_t, uint64_t, addr_t);\n";
		}
		// libriscv stops at its limits without a word. The blocks lie side by side, so the last one must reach the end.
		const auto &segment = machine.cpu.current_execute_segment();
		const uint64_t last = std::stoull(code.substr(starts.back() + 15, 16), nullptr, 16);
		if (segment.exec_end() - last > (64u << 10)) {
			throw std::runtime_error("the translation stops at " + std::to_string(last) + " of " + std::to_string(segment.exec_end()));
		}
		fprintf(stderr, "%zu blocks, all of the guest's code\n", starts.size());
		const int parts = std::stoi(argv[3]);
		size_t at = functions;
		for (int i = 0; i < parts; i++) {
			const std::string name = "init_" + std::to_string(i);
			const auto next = std::lower_bound(starts.begin(), starts.end(), functions + (table - functions) / parts * (i + 1));
			const size_t end = i == parts - 1 || next == starts.end() ? table : *next;
			std::ofstream out(std::string(argv[2]) + "/part" + std::to_string(i) + ".c", std::ios::binary);
			out << "#define INIT " << name << "\n"
				<< shared << names << code.substr(at, end - at);
			if (!out.flush()) {
				throw std::runtime_error("a part cannot be written");
			}
			declare += "void " + name + "(struct CallbackTable*, int32_t, int32_t, int32_t);\n";
			call += "\t" + name + "(a, b, c, d);\n";
			at = end;
		}
		std::ofstream out(std::string(argv[2]) + "/table.c", std::ios::binary);
		out << "#define INIT init_table\n"
			<< shared << names << declare
			<< "static void init(struct CallbackTable* a, int32_t b, int32_t c, int32_t d) {\n"
			<< call << "}\n"
			<< code.substr(table);
		if (!out.flush()) {
			throw std::runtime_error("the table cannot be written");
		}
	} catch (const std::exception &error) {
		fprintf(stderr, "%s\n", error.what());
		return 70;
	}
	return 0;
}
