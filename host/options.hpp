#pragma once

// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-License-Identifier: MIT
// What the translator and the host must agree on: it goes into the hash that ties the translated code to the guest.
#include <libriscv/machine.hpp>

using Machine = riscv::Machine<riscv::RISCV64>;
inline riscv::MachineOptions<riscv::RISCV64> machine_options() {
	riscv::MachineOptions<riscv::RISCV64> options;
	options.memory_max = 1ull << 40; // Addresses, not memory: what the computer has is the limit.
	options.translate_enabled = false; // Only the code built into the host. libriscv would otherwise load libraries from /tmp.
	options.translate_invoke_compiler = false;
	options.translation_cache = false;
	options.translate_ignore_instruction_limit = true;
	options.translate_blocks_max = 1u << 20;
	options.translate_instr_max = 1u << 30;
	return options;
}
