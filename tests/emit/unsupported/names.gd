# Member names that are C++ keywords or not ASCII. The emitter must still
# produce valid C++ (members are emitted by index, names only as strings).
extends Node

var new := 1
var default := 2
var café := 3


func _ready() -> void:
	print(new + default + café)
	print(typeof(new))  # godot-cpp names this utility type_of
