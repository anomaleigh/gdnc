# Property hooks along a script chain, as GDScriptInstance walks it: each
# level's own _get(), _set() and _get_property_list() in turn, the most
# derived first (a derived hook that declines leaves the name to the base's);
# per level, its constants, static variables, signals, methods and inner
# classes before its _get(); _property_can_revert() and
# _property_get_revert() as the only answers to property_can_revert() and
# property_get_revert(), which are false and null for a plain variable.
class Base:
	const LIMIT = 10
	static var shared := 1
	signal changed
	var hp := 5
	var stored := {}

	class Part:
		pass

	func _set(property, value):
		if property == &"base_only":
			stored[property] = value
			return true
		return false

	func _get(property):
		if property == &"base_only":
			return stored.get(property, "unset")
		if property == &"both":
			return "from base"
		return null

	func _get_property_list():
		return [{ "name": "base_only", "type": TYPE_STRING }]

	func _property_can_revert(property):
		return property == &"base_only"

	func _property_get_revert(property):
		if property == &"base_only":
			return "base default"
		return null

	func helper():
		pass


class Derived extends Base:
	var mp := 3

	func _set(property, value):
		if property == &"derived_only":
			stored[property] = value
			return true
		return false

	func _get(property):
		if property == &"derived_only":
			return stored.get(property, "unset")
		if property == &"LIMIT":
			return "derived wins over the base's constant"
		return null

	func _get_property_list():
		return [{ "name": "derived_only", "type": TYPE_STRING }]


class Plain:
	var speed := 2.0


func ours(object: Object) -> Array:
	var names := []
	for property in object.get_property_list():
		if property.name in ["hp", "stored", "mp", "base_only", "derived_only", "speed"]:
			names.append(property.name)
	return names


func test():
	var derived := Derived.new()
	derived.set(&"base_only", "b")
	derived.set(&"derived_only", "d")
	derived.set(&"nobody", 1)
	print(derived.get(&"base_only"), " ", derived.get(&"derived_only"), " ", derived.get(&"nobody"))
	print(derived.get(&"both"))
	print(derived.get(&"LIMIT"))
	print(derived.get(&"shared"))
	print(derived.get(&"changed") is Signal, " ", derived.get(&"helper") is Callable)
	print(derived.get(&"Part") != null)
	print(ours(derived))
	print(derived.property_can_revert(&"base_only"), " ", derived.property_get_revert(&"base_only"))
	print(derived.property_can_revert(&"hp"), " ", derived.property_get_revert(&"hp"))
	print(derived.property_can_revert(&"mp"), " ", derived.property_get_revert(&"mp"))

	var plain := Plain.new()
	print(ours(plain))
	print(plain.property_can_revert(&"speed"), " ", plain.property_get_revert(&"speed"))
