# Untyped locals that only ever hold an object of one type, or null
# (ScriptEmitter::find_object_locals()): their members and properties take
# the direct paths of typed ones, and anything else (null, a freed object,
# a _get()/_set(), a value the setter converts, a variable given something
# else) the lookup by name, with its results and errors.
extends Node

signal go


class Ship extends Node2D:
	var hp := 3
	var tag = "a"
	var doubled: int:
		get:
			return hp * 2
		set(value):
			hp = value


class Hooked extends Node2D:
	func _get(property):
		return Vector2(7, 7) if property == &"position" else null

	func _set(property, value):
		if property == &"rotation":
			print("_set rotation ", value)
			return true
		return false


func direct():
	var ship = Ship.new()
	for i in 3:
		ship.position += Vector2(i, 1)
		ship.hp += i
	ship.rotation = 1 # An int for a float.
	var untyped = 2.5
	ship.skew = untyped
	ship.tag = [ship.hp]
	ship.doubled = 8
	ship.name = "Named"
	print(ship.position, " ", ship.hp, " ", ship.rotation, " ", ship.skew, " ", ship.tag, " ", ship.doubled, " ", ship.name)
	print(ship.position.x, " ", ship.get("hp"))
	ship.free()


func hooked():
	var node = Hooked.new()
	node.rotation = 1.0
	print(node.position, " ", node.rotation)
	node.free()


# A variable is left untyped by a value of another type, whatever the
# order, and by one the compiler cannot be sure of.
func mixed(other):
	var value = Node2D.new()
	print(value.position)
	value.free()
	value = Rect2(1, 2, 3, 4)
	print(value.position)
	var node = Node2D.new()
	node.free()
	node = Control.new()
	print(node.position, " ", node.size)
	node.free()
	var given = Node2D.new()
	given.free()
	given = other
	print(given.name)
	for pass_number in 2:
		if pass_number == 0:
			var shared = Node2D.new()
			print(shared.position)
			shared.free()
		else:
			var shared = {"position": "key"}
			print(shared.position)


func engine_results():
	var child = get_child(0)
	child.name = "Renamed"
	print(child.name, " ", get_child(0).name)
	var cast = child as Node2D
	cast.position.x = 4.0
	print(cast.position, " ", child.position)
	var missing = get_node_or_null("missing")
	print(missing == null)
	missing = get_child(0)
	print(missing.name)


func waits():
	var ship = Ship.new()
	ship.hp = 9
	await go
	ship.position = Vector2(ship.hp, 1)
	print(ship.position, " ", ship.hp)
	ship.free()


func read_null():
	var node = Node2D.new()
	node.free()
	node = null
	print("null")
	print(node.position)
	print("not reached")


func write_null():
	var node = get_node_or_null("missing")
	print("write null")
	node.name = "x"
	print("not reached")


func read_freed():
	var ship = Ship.new()
	ship.free()
	print("freed")
	print(ship.hp)
	print("not reached")


func write_freed():
	var ship = Ship.new()
	ship.free()
	print("write freed")
	ship.position = Vector2.ZERO
	print("not reached")


func wrong_value():
	var ship = Ship.new()
	add_child(ship)
	print("wrong value")
	ship.position = "text"
	print("not reached")


func wrong_member():
	var ship = Ship.new()
	add_child(ship)
	print("wrong member")
	ship.hp = "text"
	print(ship.hp)


func unknown():
	var ship = Ship.new()
	add_child(ship)
	print("unknown")
	print(ship.missing)
	print("not reached")


# A typed variable keeps a wrong object in release builds after the failed
# check: an untyped copy of it must still be looked up by name.
func wrong_object(object):
	print("wrong object")
	var typed: Sprite2D = object
	var copy = typed
	print(copy.offset)
	print("not reached")


func test():
	direct()
	hooked()
	mixed(self)
	add_child(Node2D.new())
	engine_results()
	waits()
	go.emit()
	read_null()
	write_null()
	read_freed()
	write_freed()
	wrong_value()
	wrong_member()
	unknown()
	wrong_object(get_child(0))
