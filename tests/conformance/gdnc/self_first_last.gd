# What `self` and `self.` reach while the object is being made and while it is
# being destroyed, before and after another object is destroyed in between.
extends Node


class Other:
	var value := 1


class Part:
	extends Node2D
	signal told(what)
	var where := "nowhere"
	var health := 1:
		set(value):
			health = value
			print("  health ", value)

	func _init() -> void:
		self.where = "init"
		use()
		self.told.connect(self.hear)
		self.told.emit("connected in _init")

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			self.where = "predelete"
			use()

	func hear(what) -> void:
		print("  heard ", what, " in ", self.where)

	func use() -> void:
		for i in 2:
			self.health = i
			self.rotation = i
			self.told.emit(i)
			var method = self.hear
			method.call("by callable")
			print("  ", named(self), " ", self.rotation, " ", self.get_child_count(), " ", self.told.get_name())
			Other.new() # Destroyed at once.

	func named(node: Node) -> String:
		return node.get_class() + " " + node.where


class Counted:
	signal told(what)
	var where := "nowhere"

	func _init() -> void:
		self.where = "init"
		use()

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			where = "predelete" # In Godot a RefCounted's `self` is null by now (docs/debugging.md).
			for i in 2:
				print("  ", self.where)
				Other.new()

	func hear(what) -> void:
		print("  heard ", what, " in ", self.where)

	func use() -> void:
		for i in 2:
			self.told.emit(i)
			print("  ", self.where, " ", self.told.get_name(), " ", self.hear.get_method())
			Other.new()


func test() -> void:
	print("node")
	var part := Part.new()
	print("between")
	part.free()
	print("counted")
	var counted := Counted.new()
	print("between")
	counted = null
	print("done")
