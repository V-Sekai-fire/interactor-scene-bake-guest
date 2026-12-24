#pragma once

// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-License-Identifier: MIT
// Turns a call list into a scene, or a scene into a call list.
#include "play_calls.h"
#include "profile_check.h"
#include "scene_to_calls.h"

inline uint64_t COMPRESSED_MAX = UINT32_MAX; // A test lowers it.

inline const Bytes &convert(Bytes &p_bytes, Profile p_profile) {
	if (p_bytes.size() > 4 && (!memcmp(p_bytes.ptr(), "RSRC", 4) || !memcmp(p_bytes.ptr(), "RSCC", 4))) {
		SWAP(GuestFile::bytes, p_bytes);
		static SceneToCalls inverse;
		const Ref<PackedScene> scene = read_scene();
		ProfileCheck(p_profile, "scene").scene(scene);
		return inverse.write(scene);
	}
	ProfileCheck check(p_profile, "call list");
	const Ref<PackedScene> scene = CallsToScene(p_bytes, check).play();
	check.scene(scene);
	p_bytes.reset(); // Compressing holds the whole scene in memory once more.
	const auto refuse = [](const char *p_why) { fprintf(stderr, "call list: %s\n", p_why); _exit(65); };
	// A compressed file stores its full size in 32 bits, and Godot would write a wrong one without a word. A plain scene
	// has 64-bit offsets, so a larger one is saved plain. Godot opens both.
	String path = "res://performer.scn"; // Godot makes the names of resources from it, so it is always the same.
	while (ResourceCache::has(path)) { // Unless the scene uses another file of this name.
		path = path.insert(6, "_");
	}
	GuestFile::measuring = true;
	if (ResourceSaver::save(scene, path) != OK || GodotErrors::count) {
		refuse("the scene cannot be saved");
	}
	GuestFile::measuring = false;
	const bool compress = GuestFile::measured <= COMPRESSED_MAX;
	if (!compress) {
		GuestFile::bytes.reserve(GuestFile::measured);
	}
	if (ResourceSaver::save(scene, path, compress ? ResourceSaver::FLAG_COMPRESS : 0) != OK || GodotErrors::count) {
		refuse("the scene cannot be saved");
	}
	return GuestFile::bytes;
}
