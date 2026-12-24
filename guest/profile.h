#pragma once

// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-License-Identifier: MIT
// How much a scene may do when somebody opens it. The host and the guest share this file, which needs nothing of Godot.
// The three profiles follow the levels of V-Sekai's wasgo: docs/profiles.rst.
#include <string_view>

// Each profile allows everything that those before it allow.
enum class Profile {
	SAFE,
	WRAPPED,
	UNSAFE,
};
inline constexpr Profile PROFILES[] = { Profile::SAFE, Profile::WRAPPED, Profile::UNSAFE };
inline constexpr Profile PROFILE_DEFAULT = Profile::UNSAFE;
inline constexpr const char *PROFILE_OPTION = "--profile";
inline constexpr const char *PROFILE_USAGE = "--profile takes one of: safe, wrapped, unsafe";
inline constexpr int EXIT_USAGE = 64;

constexpr const char *profile_name(Profile p_profile) {
	switch (p_profile) {
		case Profile::SAFE:
			return "safe";
		case Profile::WRAPPED:
			return "wrapped";
		case Profile::UNSAFE:
			return "unsafe";
	}
	return "";
}
// Returns whether there is a profile of this name.
constexpr bool profile_from_name(std::string_view p_name, Profile &r_profile) {
	for (const Profile profile : PROFILES) {
		if (p_name == profile_name(profile)) {
			r_profile = profile;
			return true;
		}
	}
	return false;
}
constexpr bool profile_allows(Profile p_chosen, Profile p_needed) {
	return !(p_chosen < p_needed);
}
