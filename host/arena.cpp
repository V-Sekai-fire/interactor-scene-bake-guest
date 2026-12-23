// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-License-Identifier: MIT
// The guest's memory on Windows: reserved at once, and taken from the system as the guest first touches it.
// libriscv does the same on Linux, but on Windows it would ask for all of it at the start.
#ifdef _WIN32
#include <windows.h>

#include <cstdint>
#include <cstdio>

static char *arena = nullptr;
static size_t arena_size = 0;

static LONG CALLBACK touch(EXCEPTION_POINTERS *e) {
	constexpr size_t STEP = 1 << 20;
	const EXCEPTION_RECORD &r = *e->ExceptionRecord;
	if (r.ExceptionCode != EXCEPTION_ACCESS_VIOLATION || r.NumberParameters < 2) {
		return EXCEPTION_CONTINUE_SEARCH;
	}
	const size_t at = size_t(r.ExceptionInformation[1]) - size_t(arena);
	if (!arena || at >= arena_size) {
		return EXCEPTION_CONTINUE_SEARCH;
	}
	const size_t from = at & ~(STEP - 1), size = arena_size - from < STEP ? arena_size - from : STEP;
	if (VirtualAlloc(arena + from, size, MEM_COMMIT, PAGE_READWRITE)) {
		return EXCEPTION_CONTINUE_EXECUTION;
	}
	fprintf(stderr, "This computer has too little free memory for this scene.\n");
	fflush(stderr);
	TerminateProcess(GetCurrentProcess(), 71);
	return EXCEPTION_CONTINUE_SEARCH;
}
void *arena_reserve(size_t size) {
	arena = static_cast<char *>(VirtualAlloc(nullptr, size, MEM_RESERVE, PAGE_READWRITE));
	arena_size = size;
	AddVectoredExceptionHandler(1, touch);
	return arena;
}
void arena_release(void *p) {
	VirtualFree(p, 0, MEM_RELEASE);
	arena = nullptr;
}
#endif
