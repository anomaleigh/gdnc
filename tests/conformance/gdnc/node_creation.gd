# Numbered names, native properties and inherited script storage.
class Base extends Node2D:
	@export var health := 10


class Enemy extends Base:
	var speed := 2.5


class Intercept extends Node:
	func _set(property, value):
		if property == &"name":
			print("hook ", value, " ", typeof(value))
			return true
		return false


func label(node: Node, index: int):
	node.name = "敵%d_wave" % index
	print(node.name)


func decimal(value: int):
	print("%d" % value, " ", "level%d!" % value)


func test():
	var source := Enemy.new()
	source.health = 3
	source.speed = 5.5
	source.position = Vector2(3, 8)
	label(source, 17)
	var copy: Enemy = source.duplicate()
	print(copy.name, " ", copy.position, " ", copy.health, " ", copy.speed)
	copy.free()
	source.free()
	var hooked := Intercept.new()
	label(hooked, -2)
	hooked.free()
	decimal(0)
	decimal(9223372036854775807)
	decimal(-9223372036854775807 - 1)
	var i := 7
	print("%04d" % i, " ", "%% %d" % i)
