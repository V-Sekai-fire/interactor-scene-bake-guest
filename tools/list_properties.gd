# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
# Compares guest/profiles.txt with what a Godot really has:
#   godot --headless -s tools/list_properties.gd -- guest/profiles.txt [class ...]
# It lists what the file names and Godot lacks, and what Godot saves and the file leaves out. The second is for a person to
# review: a property belongs in the file if no value of it can reach a file, a program, a script or a node outside the scene.
# Classes named after the file are listed as if they were in it, which is how to add one.
extends SceneTree

func _init():
	var arguments := OS.get_cmdline_user_args()
	var listed := {}
	var current := ""
	for line: String in FileAccess.get_file_as_string(arguments[0]).split("\n", false):
		var words := line.strip_edges().split(" ", false)
		if line.begins_with("#") or line.begins_with("\t") and not current:
			continue
		if line.begins_with("\t"):
			for word in words.slice(1):
				listed[current].append(word.get_slice(":", 0))
		else:
			current = words[2] if words[1] == "class" else ""
			if current:
				listed[current] = []
	for name in arguments.slice(1):
		listed[name] = listed.get(name, [])
	var wrong := 0
	for name: String in listed:
		if name == "GDScript":
			continue
		if not ClassDB.class_exists(name):
			print("Godot has no class ", name)
			wrong += 1
			continue
		var saved := {}
		for property in ClassDB.class_get_property_list(name, true):
			if property.usage & PROPERTY_USAGE_STORAGE:
				saved[property.name] = property
		var left_out := []
		for property: String in saved:
			if not listed[name].any(func(pattern): return property == pattern or "#" in pattern and property.match(pattern.replace("#", "*"))):
				left_out.append("%s (%s)" % [property, saved[property].hint_string if saved[property].type == TYPE_OBJECT else type_string(saved[property].type)])
		if left_out:
			print(name, " leaves out: ", ", ".join(left_out))
		for pattern: String in listed[name]:
			if not saved.has(pattern) and not "#" in pattern and not "*" in pattern and not _has_after_change(name, pattern):
				print("Godot saves no ", name, ".", pattern)
				wrong += 1
	print(wrong, " wrong")
	quit(1 if wrong else 0)

# A class can add properties to its list that ClassDB does not know.
func _has_after_change(p_class: String, p_property: String) -> bool:
	if not ClassDB.can_instantiate(p_class):
		return false
	var object: Object = ClassDB.instantiate(p_class)
	var found: bool = object.get_property_list().any(func(p): return p.name == p_property) or object.get(p_property) != null
	if object is Node:
		object.free()
	return found
