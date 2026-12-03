# Main scene script for the Spike 1 test project.
# tests/emit/spike1/script_1.cpp is the C++ `gdnc emit` generates from it;
# tools/spike3_check.py checks it against that golden file.
extends Node

const Counter = preload("res://counter.gd")

## Set to 5 in main.tscn, so the output proves the scene value wins over the default.
@export var speed: int = 3

var frames := 0
var counter


func _ready() -> void:
	counter = Counter.new()
	$Label.text = "speed=%d" % speed
	print("ready ", $Label.text)


func _process(_delta: float) -> void:
	frames += 1
	var total: int = counter.add(speed)
	if frames == 3:
		print("frames=", frames, " total=", total)
		get_tree().quit()
