extends Node

## The character performs once when the scene starts. Call perform() to play the
## recording again and stop() to end it early.

var performing := true

func _ready() -> void:
	$Tree.animation_finished.connect(_finished)

func perform() -> void:
	performing = true

func stop() -> void:
	performing = false

func _finished(clip: StringName) -> void:
	if clip == &"perform":
		performing = false
