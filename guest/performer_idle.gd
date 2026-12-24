extends Node

var performing := false

func perform() -> void:
	performing = true

func stop() -> void:
	performing = false
