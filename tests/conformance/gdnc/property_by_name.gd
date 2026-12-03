# Script variables read and written by name, through the engine (get(),
# set(), untyped access): the bridge's PropertyDesc get and set write in
# place (bridge/src/class_info.h). A value of another type is converted as
# GDScriptInstance::set() converts it, or refused.
class Holder:
	var count := 1
	var ratio := 0.5
	var spot := Vector2i(1, 2)
	var basis := Basis.IDENTITY
	var label := "x"
	var tags: Array[String] = ["a"]
	var any = null
	var node: Node
	var watched := 0:
		set(value):
			watched = value * 2
		get:
			return watched + 1

	static var shared := 7


# Names an untyped access finds past the script's variables: a constant, a
# signal, the engine class's property, and the script's _get()/_set().
class Named extends Node:
	const LIMIT := 3
	signal changed
	var level := 1
	var extra := {}

	func _get(property: StringName) -> Variant:
		return extra.get(property)

	func _set(property: StringName, value: Variant) -> bool:
		if property == &"dynamic":
			extra[property] = value
			return true
		return false


func test() -> void:
	var h := Holder.new()
	var u = h
	print(u.count, " ", u.ratio, " ", u.spot, " ", u.basis, " ", u.label, " ", u.tags, " ", u.any, " ", u.node, " ", u.watched)
	h.set("count", 2.9)
	h.set("ratio", 3)
	h.set("spot", Vector2(3.7, -1.2))
	h.set("label", &"name")
	h.set("tags", ["b", "c"] as Array[String])
	h.set("any", [1])
	h.set("watched", 5)
	print(h.get("count"), " ", h.get("ratio"), " ", h.get("spot"), " ", h.get("label"), " ", typeof(h.get("label")), " ", h.get("tags"), " ", h.get("any"), " ", h.get("watched"))
	# A String converts to an int as int() converts it; values with no
	# conversion leave the variable as it was.
	h.set("count", "not a number")
	h.set("spot", "nope")
	h.set("node", RefCounted.new())
	print(h.count, " ", h.spot, " ", h.node)
	u.count = 40
	u.spot += Vector2i(1, 1)
	print(h.count, " ", h.spot)
	print(Holder.shared, " ", h.get("shared"))
	h.set("shared", 8.0)
	print(Holder.shared)

	var n = Named.new()
	n.name = "Named"
	n.level = 2.5
	n.dynamic = "d"
	print(n.LIMIT, " ", n.changed, " ", n.name, " ", n.level, " ", n.dynamic)
	n.free()
	print(n.level)
