# `base[key]` read into an int, a float, a bool or a value type
# (gdnc::get_keyed_native()): typed and untyped Dictionaries with int,
# String and StringName keys, a key of the other string type (the engine's
# lookup), an Array and an object read by key, a member, and missing keys
# (the converted nil in release builds).
class Holder:
	extends RefCounted
	var speed := 2.5


var stats := {"hp": 30, "speed": 1.5, "alive": true, &"spot": Vector2(3, 4)}


func test():
	var inventory: Dictionary[String, int] = {"gem": 2, "key": 1}
	var scores: Dictionary[int, float] = {1: 0.5, 7: -2.25}
	var names: Dictionary[StringName, Vector2i] = {&"cell": Vector2i(2, -3)}
	var gem_name := &"gem"
	var hp: int = stats["hp"]
	var speed: float = stats["speed"]
	var alive: bool = stats["alive"]
	var spot: Vector2 = stats[&"spot"]
	print(hp, " ", speed, " ", alive, " ", spot, " ", inventory["gem"] + inventory["key"], " ", scores[7] * 2.0, " ", names[&"cell"] * 3)
	print(inventory[gem_name], " ", names["cell"])
	var values := [10, 20, 30]
	var index = 1
	var picked: int = values[index]
	var holder := Holder.new()
	var through: float = holder["speed"]
	var from_int: float = stats["hp"]
	print(picked, " ", through, " ", from_int)
	print(missing_int(inventory))
	print(missing_vector())
	print(missing_untyped())
	print("end")


func missing_int(inventory: Dictionary[String, int]) -> int:
	var kept := 7
	kept = inventory["sword"] # Runtime error.
	return kept


func missing_vector() -> Vector2:
	var kept := Vector2(5, 5)
	kept = stats["nowhere"] # Runtime error.
	return kept


func missing_untyped() -> float:
	var table = {"a": 1.0}
	var kept := 2.5
	kept = table["b"] # Runtime error.
	return kept
