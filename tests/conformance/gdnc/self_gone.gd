# What `self.` reaches after a function called in between freed the object, or
# gave it another script: the lookup by name, with its error, and never what
# the function found before.
extends Node

class Going:
	extends Node2D
	signal told(what)
	static var shared := 1
	var number := 0
	var loose = 0
	var floats = PackedFloat32Array([1, 2, 3, 4])
	var typed := PackedFloat32Array([1, 2, 3, 4])
	var list = [1, 2, 3, 4]
	var end := -1

	func hear(what) -> void:
		print("heard ", what)

	# Runs in every pass; ends the object in pass `end`.
	func step(i: int) -> void:
		if i == end:
			finish.call(self)

	var finish := Callable()

	func members(times: int) -> void:
		var last := end # A bare read of a variable that is gone is no lookup.
		for i in times:
			self.number += 1
			self.loose += 2
			self.floats[i] += 0.5
			self.typed[i] += 0.5
			self.list[i] = i * 10
			step(i)
			if i == last:
				break
		self.number = 70

	func late_number() -> void:
		self.number = 1
		step(end)
		self.number = 70
		print("went on")

	func late_loose() -> void:
		self.loose = 1
		step(end)
		self.loose = 70
		print("went on")

	func late_floats() -> void:
		self.floats[0] = 1
		step(end)
		self.floats[0] = 70
		print("went on")

	func late_add() -> void:
		self.floats[0] += 1
		step(end)
		self.floats[0] += 70
		print("went on")

	func late_property() -> void:
		self.rotation = 1
		step(end)
		self.rotation = 70
		print("went on")

	func late_property_read() -> void:
		var got = self.z_index
		step(end)
		got = self.z_index
		print("went on")

	func late_method() -> void:
		self.set_z_index(1)
		step(end)
		self.set_z_index(2)
		print("went on")

	func late_method_result() -> void:
		var got = self.get_z_index()
		step(end)
		got = self.get_z_index()
		print("went on ", got)

	func late_signal() -> void:
		self.told.emit(1)
		step(end)
		self.told.emit(2)
		print("went on")

	func late_signal_value() -> void:
		var got = self.told
		step(end)
		got = self.told
		print("went on")

	func late_callable() -> void:
		var got = self.hear
		step(end)
		got = self.hear
		print("went on")

	var guarded := 1:
		set(value):
			guarded = value
			step(end)
	var computed := 1:
		get:
			return computed

	func late_setter() -> void:
		self.guarded = 5
		self.guarded = 6
		self.number = 70
		print("went on")

	func late_getter() -> void:
		var got = self.computed
		step(end)
		got = self.computed
		print("went on")

	func late_self() -> void:
		step(end)
		Going.tell(self)
		print("went on")

	static func tell(who) -> void:
		print("told of ", is_instance_valid(who))

	func late_await() -> void:
		step(end)
		await self.told
		print("resumed")

	func late_static() -> void:
		self.shared = 5
		step(end)
		self.shared = 6
		print("went on ", Going.shared)


class Replacement:
	extends Node2D
	signal told(what)
	var before := "first"
	var number := 100
	var loose = 200
	var floats = PackedFloat32Array([10, 20, 30, 40])
	var typed := PackedFloat32Array([10, 20, 30, 40])
	var list = [10, 20, 30, 40]

	@warning_ignore("native_method_override")
	func set_z_index(to) -> void:
		print("the new script's ", to)

	func hear(what) -> void:
		print("new heard ", what)


static func stay(_who) -> void:
	pass


static func swap(who) -> void:
	who.set_script(Replacement)


# Debug builds refuse, as a function called by name is running.
static func leave(who) -> void:
	who.free()


const LATE := ["late_number", "late_loose", "late_floats", "late_add", "late_property", "late_property_read", "late_method", "late_method_result", "late_signal", "late_signal_value", "late_callable", "late_setter", "late_getter", "late_self", "late_static"]


func test():
	for name: String in LATE:
		for how in 3:
			print("- ", name, " ", ["stays", "swapped", "freed"][how])
			var one := Going.new()
			one.told.connect(one.hear)
			one.end = 0
			if how == 2 and name.begins_with("late_method"):
				continue # Godot's release interpreter crashes: see free_own_object.gd.
			one.finish = [stay, swap, leave][how]
			one.call(name)
			if is_instance_valid(one):
				print(one.get("number"), " ", one.get("loose"), " ", one.get("floats"), " ", one.rotation, " ", one.get("before"))
				one.free()
	for last in [-1, 0, 2, 3]:
		var two := Going.new()
		two.end = last
		two.finish = func(who): who.set_script(Replacement)
		two.members(4)
		print(last, " ", two.number, " ", two.loose, " ", two.floats, " ", two.typed, " ", two.list)
		two.free()
	# Others of the class come and go: `self` stays.
	var three := Going.new()
	three.end = 1
	three.finish = func(_who): for i in 3: Going.new().free()
	three.members(4)
	print(three.number, " ", three.loose, " ", three.floats, " ", three.typed, " ", three.list)
	three.free()
