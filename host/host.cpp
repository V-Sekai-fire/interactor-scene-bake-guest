// Runs the scene guest: a tape on standard input, a .scn on standard output.
// The guest gets no files and no network. It reaches the GPU through five calls
// that follow Godot's RenderingDevice: create a shader and a buffer, dispatch,
// read a buffer, free it.
#include <libriscv/machine.hpp>
#include "gpu.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
using Machine = riscv::Machine<riscv::RISCV64>;
static std::vector<uint8_t> tape, scene;
static size_t at = 0;
static Gpu gpu;

static std::vector<uint8_t> load(const std::string &path) {
	std::ifstream file(path, std::ios::binary);
	if (!file) throw std::runtime_error("cannot read " + path);
	return { std::istreambuf_iterator<char>(file), {} };
}
static std::vector<uint8_t> copy(Machine &m, uint64_t address, uint64_t size) {
	if (size > (256u << 20)) throw std::runtime_error("the guest asked for too large a copy");
	std::vector<uint8_t> out(size);
	m.copy_from_guest(out.data(), address, size);
	return out;
}
static void install() {
	// libriscv's Windows build answers every query with the first break, which
	// makes the guest's heap overwrite its thread data. Remember the break.
	Machine::install_syscall_handler(214, [](Machine &m) {
		const uint64_t start = m.memory.heap_address(), want = m.sysarg(0);
		if (want >= start) m.memory.set_brk_address(std::min(want, start + riscv::Memory<riscv::RISCV64>::BRK_MAX));
		m.set_result(m.memory.brk_address());
	});
	static auto other = Machine::syscall_handlers[64];
	Machine::install_syscall_handler(64, [](Machine &m) {
		if (m.sysarg<int>(0) != 1) { other(m); return; }
		const uint64_t from = m.sysarg(1), size = m.sysarg(2);
		const size_t end = scene.size();
		scene.resize(end + size);
		m.copy_from_guest(scene.data() + end, from, size);
		m.set_result(size);
	});
	Machine::install_syscall_handler(470, [](Machine &m) { m.set_result(gpu.shader_create(copy(m, m.sysarg(0), m.sysarg(1)))); });
	Machine::install_syscall_handler(471, [](Machine &m) {
		const uint64_t size = m.sysarg(0), from = m.sysarg(1);
		m.set_result(gpu.storage_buffer_create(size, from ? copy(m, from, size) : std::vector<uint8_t>()));
	});
	Machine::install_syscall_handler(472, [](Machine &m) {
		const std::vector<uint8_t> raw = copy(m, m.sysarg(1), m.sysarg(2) * 4);
		std::vector<uint32_t> buffers(raw.size() / 4);
		memcpy(buffers.data(), raw.data(), raw.size());
		gpu.dispatch(m.sysarg(0), buffers, m.sysarg(3), m.sysarg(4), m.sysarg(5));
		m.set_result(0);
	});
	Machine::install_syscall_handler(473, [](Machine &m) {
		const std::vector<uint8_t> data = gpu.buffer_get_data(m.sysarg(0));
		if (data.size() != uint64_t(m.sysarg(2))) throw std::runtime_error("the guest read a buffer with the wrong size");
		m.copy_to_guest(m.sysarg(1), data.data(), data.size());
		m.set_result(0);
	});
	Machine::install_syscall_handler(474, [](Machine &m) { gpu.free_rid(m.sysarg(0)); m.set_result(0); });
}
int main(int argc, char **argv) {
#ifdef _WIN32
	_setmode(0, _O_BINARY);
	_setmode(1, _O_BINARY);
#endif
	std::string elf, cache;
	bool probe = false;
	for (int i = 1; i < argc; i++) {
		const std::string arg = argv[i];
		if (arg == "--probe") probe = true;
		else if (arg == "--cache" && i + 1 < argc) cache = argv[++i];
		else elf = arg;
	}
	if (!probe && elf.empty()) { fprintf(stderr, "scene-bake [--cache file] guest.elf < tape > scene.scn\nscene-bake --probe\n"); return 64; }
	try {
		gpu.open(cache);
		if (probe) { printf("{\"gpu\":\"%s\"}\n", gpu.name().c_str()); return 0; }
		const std::vector<uint8_t> program = load(elf);
		std::vector<uint8_t> piece(1 << 20);
		for (size_t n; (n = fread(piece.data(), 1, piece.size(), stdin)) > 0;) tape.insert(tape.end(), piece.begin(), piece.begin() + n);
		riscv::MachineOptions<riscv::RISCV64> options;
		options.memory_max = 3ull << 30;
		Machine m{ program, options };
		m.setup_linux({ "guest" }, { "LC_ALL=C" });
		m.setup_linux_syscalls(false, false);
		m.setup_posix_threads();
		m.set_stdin([](const Machine &, char *to, size_t n) -> long {
			n = std::min(n, tape.size() - at);
			memcpy(to, tape.data() + at, n);
			at += n;
			return n;
		});
		m.set_printer([](const Machine &, const char *text, size_t n) { fwrite(text, 1, n, stderr); });
		install();
		try {
			m.simulate(UINT64_MAX);
		} catch (const riscv::MachineException &error) {
			fprintf(stderr, "The scene guest stopped at %#llx: %s (%#llx)\n", (unsigned long long)m.cpu.pc(), error.what(), (unsigned long long)error.data());
			for (int i = 1; i < 32 && getenv("SCENE_BAKE_REGISTERS"); i++) fprintf(stderr, "x%d %#llx\n", i, (unsigned long long)m.cpu.reg(i));
			return 70;
		}
		if (const int code = m.return_value<int>()) return code;
		gpu.save_cache();
	} catch (const std::exception &error) { fprintf(stderr, "%s\n", error.what()); return 70; }
	if (scene.empty()) { fprintf(stderr, "the guest wrote no scene\n"); return 70; }
	if (fwrite(scene.data(), 1, scene.size(), stdout) != scene.size() || fflush(stdout)) return 74;
	return 0;
}
