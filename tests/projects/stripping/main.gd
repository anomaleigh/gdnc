# Each block uses an engine feature that finds a member by name (see
# project.godot). Every name involved is used only this way.
extends Node


# `for` over an object calls _iter_init/_iter_next/_iter_get by name.
class Countdown:
	var left: int

	func _init(from: int) -> void:
		left = from

	func _iter_init(_state: Array) -> bool:
		return left > 0

	func _iter_next(_state: Array) -> bool:
		left -= 1
		return left > 0

	func _iter_get(_state: Variant) -> Variant:
		return left


# @export_storage: saved and duplicated, though not shown in the inspector.
class Inventory extends Resource:
	@export_storage var slots: Array = []

	func fill() -> void:
		slots = [1, 2]

	func describe() -> String:
		return str(slots)


var shake := Vector2.ZERO
var stats := { "hp": 3 }


func _ready() -> void:
	var counted := []
	for n in Countdown.new(3):
		counted.append(n)
	print("iterated ", counted)

	var inventory := Inventory.new()
	inventory.fill()
	print("duplicated ", (inventory.duplicate() as Inventory).describe())

	# Property paths in String constants.
	set_indexed("shake:x", 4.0)
	print("shake ", shake)

	# A method named inside an expression.
	var expression := Expression.new()
	expression.parse("triple(5)")
	print("expression ", expression.execute([], self))

	# Signal connections saved in binary scenes, plain and compressed.
	add_child((load("res://part.scn") as PackedScene).instantiate())
	add_child((load("res://part_compressed.scn") as PackedScene).instantiate())

	get_tree().quit()


func triple(value: int) -> int:
	return value * 3
