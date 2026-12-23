#pragma once

// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-License-Identifier: MIT
// Turns a call list into a scene, or a scene into a call list.
#include "play_calls.h"
#include "scene_to_calls.h"

inline uint64_t COMPRESSED_MAX = UINT32_MAX; // A test lowers it.

inline const Bytes &convert(Bytes &p_bytes) {
	if (p_bytes.size() > 4 && (!memcmp(p_bytes.ptr(), "RSRC", 4) || !memcmp(p_bytes.ptr(), "RSCC", 4))) {
		SWAP(GuestFile::bytes, p_bytes);
		static SceneToCalls inverse;
		return inverse.write(read_scene());
	}
	const Ref<PackedScene> scene = CallsToScene(p_bytes).play();
	p_bytes.reset(); // Compressing holds the whole scene in memory once more.
	const auto refuse = [](const char *p_why) { fprintf(stderr, "call list: %s\n", p_why); _exit(65); };
	// A compressed file stores its full size in 32 bits, and Godot would write a wrong one without a word. A plain scene
	// has 64-bit offsets, so a larger one is saved plain. Godot opens both.
	GuestFile::measuring = true;
	if (ResourceSaver::save(scene, "res://performer.scn") != OK || GodotErrors::count) {
		refuse("the scene cannot be saved");
	}
	GuestFile::measuring = false;
	const bool compress = GuestFile::measured <= COMPRESSED_MAX;
	if (!compress) {
		GuestFile::bytes.reserve(GuestFile::measured);
	}
	if (ResourceSaver::save(scene, "res://performer.scn", compress ? ResourceSaver::FLAG_COMPRESS : 0) != OK || GodotErrors::count) {
		refuse("the scene cannot be saved");
	}
	return GuestFile::bytes;
}
