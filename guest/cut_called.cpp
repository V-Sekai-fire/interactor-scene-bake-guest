// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <cstdlib>
extern "C" [[noreturn]] void guest_cut_called(const char *p_n) {
	fprintf(stderr, "guest: a part of Godot that was cut away was called: %s\n", p_n);
	_Exit(70);
}
