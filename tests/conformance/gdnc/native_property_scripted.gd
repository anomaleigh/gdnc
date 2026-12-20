# Engine properties of an object with a compiled script, reached through a
# variable of its engine class (gdnc::get_native_property()): direct where
# the script has no _get()/_set(), through Object::get()/set() where it
# has them, its own or a base class's. In a file of its own, without
# errors, so that release builds run it too.
class Hooked extends Node2D:
	func _get(property):
		if property == &"position":
			return Vector2(7, 7)
		return null

	func _set(property, value):
		if property == &"rotation":
			print("_set rotation ", value)
			return true
		return false


class HookedChild extends Hooked:
	var extra := 1


class Plain extends Node2D:
	var fuel := 1.0


func test():
	var hooked: Node2D = Hooked.new()
	print(hooked.position)
	hooked.rotation = 1.0
	print(hooked.rotation)
	hooked.free()

	var child: Node2D = HookedChild.new()
	print(child.position)
	child.rotation = 2.0
	print(child.rotation)
	child.position.x += 1.0
	print(child.position)
	child.free()

	var plain: Node2D = Plain.new()
	for i in 3:
		plain.position.x += 1.0
	plain.rotation = 0.25
	plain.visible = false
	print(plain.position, " ", plain.rotation, " ", plain.visible, " ", plain.fuel)
	plain.free()

	# Reuse each accessor cache across receivers with different hooks.
	for receiver in [Node2D.new(), HookedChild.new(), Plain.new(), Hooked.new(), Node2D.new()]:
		exercise(receiver)
		receiver.free()


func exercise(receiver: Node2D):
	receiver.rotation = 0.5
	print(receiver.position, " ", receiver.rotation)
