# `self.` where compiled code goes straight to the variable, setter, property,
# method or signal the lookup by name would find: whatever the variable holds,
# whoever overrides it, and with values and indexes that do not fit.
extends Node


class Asked:
	var log: Array[String] = []
	var owner: Object

	func _get(property):
		if property == &"log" or property == &"owner":
			return null
		log.append("get " + str(property))
		if owner:
			owner.loose = PackedInt32Array([7, 7, 7])
		return 5

	func _set(property, value):
		log.append("set %s %s" % [property, value])
		return true


class Parted:
	var owner: Object

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE and owner:
			print("parted, holding ", owner.list.size())
			owner.list = ["replaced"]


class Base:
	extends Node2D
	signal told(a, b)
	var loose = PackedFloat32Array([1, 2, 3])
	var other = PackedFloat32Array([10, 20, 30])
	var typed := PackedInt32Array([1, 2, 3])
	var words := PackedStringArray(["a", "b"])
	var ints: Array[int] = [1, 2, 3]
	var list := [1, 2, 3]
	var map = {"a": 1}
	var typed_map: Dictionary[String, int] = {"a": 1}
	var kept: Asked
	var hits := 0
	var health := 10:
		set(value):
			print("health ", health, " to ", value)
			health = clampi(value, 0, 100)
	var doubled := 3:
		get:
			hits += 1
			return doubled * 2
	var both = 1:
		set = set_both, get = get_both
	var only_set := 0:
		set(value):
			only_set = value + 1
	signal go_on
	var slow := 0:
		set(value):
			await go_on
			slow = value
	var only_get := 0:
		get:
			return only_get + 100

	func set_both(value) -> void:
		print("base set ", value)
		both = value

	func get_both():
		return [both]

	func steps(i) -> void:
		self.loose[i] += 1
		self.loose[i] = self.loose[i] + self.other[i] * 2
		self.typed[i] += 4
		self.typed[i] = self.loose[i]
		self.ints[i] *= 3
		self.other[0] = self.typed[i] % 7
		self.words[i % 2] += str(i)
		print(loose, other, typed, ints, words)

	func one(i, value) -> void:
		self.loose[i] = value
		print("one ", typeof(self.loose) if self.loose is Object else self.loose)

	func add(i, value) -> void:
		self.loose[i] += value
		print("add ", typeof(self.loose) if self.loose is Object else self.loose)

	func add_typed(i: int, value) -> void:
		self.typed[i] += value
		print("add typed ", typed)

	func from(i) -> void:
		self.loose[i] = self.other[i] + 1
		print("from ", loose, " ", other)

	func from_added(i) -> void:
		self.loose[i] += self.other[i]
		print("from added ", loose)

	func replaced() -> void:
		self.loose[0] += replace()
		print("replaced ", loose)
		self.loose[replace_at(1)] = 5
		print("replaced ", loose)

	func replace() -> float:
		loose = PackedFloat32Array([50, 60])
		return 0.5

	func replace_at(i: int) -> int:
		loose = PackedFloat32Array([70, 80])
		return i

	func shared() -> void:
		var before = self.loose
		var copy = self.loose.duplicate()
		self.loose[0] = 99
		self.loose[1] += 1
		print(before, copy, loose)

	func accessors() -> void:
		self.health = 5
		self.health -= 1
		self.health = 7.9
		self.health += 200
		print(health, " ", self.health)
		self.doubled = 4
		self.doubled += 1
		print(self.doubled, " ", hits)
		self.both = "s"
		self.both += ["t"]
		print(self.both)
		self.only_set = 4
		self.only_set += 1
		self.only_get = 4
		self.only_get += 1
		print(self.only_set, " ", self.only_get)
		self.slow = 5
		self.slow += 2
		print("not yet ", slow)
		self.go_on.emit()
		print("set ", slow)

	func wrong_health(value) -> void:
		self.health = value
		print("went on")

	func properties() -> void:
		self.position = Vector2(1, 2)
		self.position.x += 1
		self.position += Vector2(3, 3)
		self.rotation = 1
		self.z_index = 4.7
		self.name = "me"
		self.visible = not self.visible
		self.modulate.a = 0.5
		self.texture_filter = CanvasItem.TEXTURE_FILTER_LINEAR
		print(position, " ", rotation, " ", z_index, " ", name, " ", visible, " ", modulate, " ", texture_filter, " ", self.position, self.name)

	func wrong_property(value) -> void:
		self.z_index = value
		print("z ", self.z_index)

	func methods() -> void:
		self.set_position(Vector2(4, 5))
		self.translate(Vector2.ONE)
		self.set_name("named")
		var child := Node.new()
		self.add_child(child)
		self.add_child(Node.new(), true)
		print(self.get_child_count(), " ", self.get_child(0) == child, " ", self.get_position(), " ", self.get_name(), " ", self.is_inside_tree(), " ", self.get_children().size())
		self.move_child(child, 1)
		self.remove_child(child)
		child.free()
		self.set_meta(&"m", [1])
		print(self.get_meta(&"m"), self.has_meta(&"n"), self.get_index(), self.get_path_to(self), self.to_string() == str(self))
		self.set_z_index(3.9)
		self.set_z_index(true)
		print(self.get_z_index(), " ", self.has_method("steps"), " ", self.is_class("Node2D"), " ", self.get_class())
		self.set("z_index", 2)
		print(self.get("z_index"), " ", self.call("get_z_index"), " ", self.callv("get_z_index", []))

	func wrong_method(value) -> void:
		self.set_z_index(value)
		print("z ", get_z_index())

	func signals() -> void:
		self.told.connect(hear)
		self.told.emit(1, "x")
		var held = self.told
		held.emit(2, self)
		self.told.emit(self.loose, null)
		print(self.told.is_connected(self.hear), " ", self.told.get_connections().size())
		self.told.disconnect(self.hear)
		self.told.emit(3, 3)

	func hear(a, b) -> void:
		print("heard ", a, " ", b if not b is Object else "object")

	func names() -> void:
		self.map.a = 2
		self.map.a += 5
		self.map.b = "new"
		self.map.a = null
		self.typed_map.a = 4
		self.typed_map.a += 2
		self.typed_map.c = 6
		print(map, typed_map)

	func name_of(value) -> void:
		self.map.a = value
		print("map ", map)

	func typed_name(value) -> void:
		self.typed_map.a = value
		print("typed map ", typed_map)

	func elements() -> void:
		var parted := Parted.new()
		parted.owner = self
		self.list = [parted, 2]
		parted = null
		self.list[0] = "over it"
		print("list ", list)


class Child:
	extends Base

	func set_both(value) -> void:
		print("child set ", value)
		super([value])

	@warning_ignore("native_method_override")
	func set_z_index(to) -> void:
		print("child z ", to)


class Hooked:
	extends Base

	func _set(property, value) -> bool:
		if property == &"z_index" or property == &"made_up":
			print("hooked set ", property, " ", value)
			return true
		return false

	func _get(property):
		if property == &"z_index":
			return -1


func test():
	for one: Base in [Base.new(), Child.new(), Hooked.new()]:
		print("--- ", ["base", "child", "hooked"][int(one is Child) + 2 * int(one is Hooked)])
		for i in 3:
			one.steps(i)
		one.shared()
		one.replaced()
		one.accessors()
		one.properties()
		one.methods()
		one.signals()
		one.names()
		one.elements()
		one.free()
	print("--- values")
	var two := Base.new()
	for value in [3, 1.5, true]:
		two.one(1, value)
		two.add(-1, value)
	holding(two)
	misfits(two)
	two.free()


func holding(two: Base) -> void:
	for held in [[1, 2, 3], ["a", "b"], {0: 1, 1: 2}, Vector3(1, 2, 3), PackedInt64Array([1, 2]), PackedColorArray([Color.RED, Color.BLUE])]:
		two.loose = held
		two.one(1, held[0])
		two.add(1, held[0])
	two.loose = "text"
	two.one(1, "E")
	var asked := Asked.new()
	two.loose = asked
	two.one("any", 1)
	two.add("any", 1)
	print(asked.log)
	# An object read between the two uses of the variable replaces it.
	asked.owner = two
	two.loose = PackedFloat32Array([1, 2, 3])
	two.other = asked
	var before = two.loose
	two.from(1)
	print(before)
	two.loose = PackedFloat32Array([1, 2, 3])
	before = two.loose
	two.from_added(1)
	print(before)
	asked.owner = null
	two.other = PackedFloat32Array([10, 20, 30])


func misfits(two: Base) -> void:
	two.loose = PackedFloat32Array([1, 2, 3])
	two.one(9, 1)
	two.one(0, "text")
	two.add(9, 1)
	two.add(0, "text")
	two.add_typed(9, 1)
	two.add_typed(0, 0.5)
	two.add_typed(0, null)
	two.from(7)
	two.loose = null
	two.one(0, 1)
	two.add(0, 1)
	two.wrong_health([])
	two.wrong_health(null)
	two.wrong_property("text")
	two.wrong_property(null)
	two.wrong_method("text")
	two.wrong_method(null)
	two.name_of({}.get("none"))
	two.map = {"a": 1}
	two.map.make_read_only()
	two.name_of(3)
	two.map = {}
	two.name_of(4)
	two.map = {&"a": 1, 1: 2}
	two.name_of(5)
	two.typed_name("text")
	two.typed_name(2.5)
	two.map = 5
	two.name_of(1)
	two.map = null
	two.name_of(1)
