// Turns a call list into a scene, or a scene into a call list.
#pragma once
#include "play_calls.h"
#include "scene_to_calls.h"

inline const Bytes &convert(Bytes &bytes) {
	if (bytes.size() > 4 && (!memcmp(bytes.ptr(), "RSRC", 4) || !memcmp(bytes.ptr(), "RSCC", 4))) {
		SWAP(GuestFile::bytes, bytes);
		static SceneToCalls inverse;
		return inverse.write(read_scene());
	}
	const Ref<PackedScene> scene = CallsToScene(bytes).play();
	bytes.reset(); // Compressing holds the whole scene in memory once more.
	const auto refuse = [](const char *why) { fprintf(stderr, "call list: %s\n", why); _exit(65); };
	// A compressed file stores its full size in 32 bits, and Godot would write a wrong one without a word.
	GuestFile::measuring = true;
	if (ResourceSaver::save(scene, "res://performer.scn") != OK || GodotErrors::count) refuse("the scene cannot be saved");
	GuestFile::measuring = false;
	if (GuestFile::measured > UINT32_MAX) refuse("the scene is over 4 GB");
	if (ResourceSaver::save(scene, "res://performer.scn", ResourceSaver::FLAG_COMPRESS) != OK || GodotErrors::count) refuse("the scene cannot be saved");
	return GuestFile::bytes;
}
