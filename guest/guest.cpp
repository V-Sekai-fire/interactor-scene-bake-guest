// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-License-Identifier: MIT
// Godot's object core as a guest: a call list or a scene comes in, and the other goes out.
// Its arguments name the profile, which it needs: nothing is allowed by default.
#include "convert.h"

int main(int argc, char **argv) {
	Profile profile;
	if (argc != 3 || String(argv[1]) != PROFILE_OPTION || !profile_from_name(argv[2], profile)) {
		fprintf(stderr, "%s\n", PROFILE_USAGE);
		_exit(EXIT_USAGE);
	}
	start_godot();
	Bytes bytes;
	size_t n = 0;
	for (;;) {
		if (bytes.size() < n + (1 << 20)) {
			bytes.resize(MAX(n + n / 2, size_t(1) << 21));
		}
		const ssize_t k = read(0, bytes.ptr() + n, MIN(bytes.size() - n, size_t(8) << 20));
		if (k < 0) {
			fprintf(stderr, "the input cannot be read\n");
			_exit(74);
		}
		if (k == 0) {
			break;
		}
		n += k;
	}
	bytes.resize(n);
	const Bytes &out = convert(bytes, profile);
	for (n = 0; n < out.size();) {
		const ssize_t k = write(1, out.ptr() + n, out.size() - n);
		if (k <= 0) {
			_exit(74);
		}
		n += k;
	}
	_exit(0);
}
