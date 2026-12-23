#include <cstdio>
#include <cstdlib>
extern "C" [[noreturn]] void guest_cut_called(const char *n) { fprintf(stderr, "guest: a part of Godot that was cut away was called: %s\n", n); _Exit(70); }
