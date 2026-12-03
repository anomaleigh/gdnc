# Autoload scene (settings.tscn), with a value set in the inspector.
extends Node

@export var difficulty := 1
@export var volume_db := 0.0

@onready var label: Label = $Label


func describe() -> String:
	return "difficulty %d, volume %.1f dB, label '%s'" % [difficulty, volume_db, label.text]
