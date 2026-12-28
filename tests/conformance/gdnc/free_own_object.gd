# free() called by a script on its own object, by name alone (GDScript refuses
# `self.free()`): the object goes, and the function goes on without it. Debug
# builds refuse while the object is called through the engine by name.
extends Node


class Leaver:
	extends Node2D
	signal told
	var kept := [1]

	func _init() -> void:
		told.connect(leave)

	func leave() -> void:
		print("leaving ", kept)
		free()
		print("went on")

	func leave_later(times: int) -> int:
		for i in times:
			if i == 1:
				free()
				return i
		return -1

	func leave_then_use() -> void:
		self.set_z_index(1)
		var before := self.get_z_index()
		free()
		self.set_z_index(2)
		var after = self.get_z_index()
		print("used ", before, " ", after)
		hold(self)

	func hold(who) -> void:
		print("held ", is_instance_valid(who))

	func through_another() -> void:
		leave()
		print("back")

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("gone ", kept)


class Plain:
	extends Object
	var name := "plain"

	func leave() -> String:
		var before := name
		free()
		return before


class Counted:
	extends RefCounted

	func leave() -> void:
		free()
		print("counted went on")


class Child:
	extends Leaver

	func leave() -> void:
		super()
		print("child went on")


func test():
	var typed := Leaver.new()
	typed.leave()
	left(typed)
	var untyped = Leaver.new()
	untyped.leave()
	left(untyped)
	var signalled := Leaver.new()
	signalled.told.emit()
	left(signalled)
	var called := Leaver.new()
	called.leave.call()
	left(called)
	var later := Leaver.new()
	print(later.leave_later(3))
	left(later)
	var another := Leaver.new()
	another.add_child(Leaver.new())
	another.through_another()
	left(another)
	var used := Leaver.new()
	used.leave_then_use()
	left(used)
	var plain := Plain.new()
	print(plain.leave())
	left(plain)
	var child := Child.new()
	child.leave()
	left(child)
	counted()
	var deferred := Leaver.new()
	deferred.leave.call_deferred()
	await get_tree_of().process_frame
	left(deferred)


func get_tree_of() -> SceneTree:
	return Engine.get_main_loop()


# Godot's release builds free a RefCounted all the same, and crash later.
func counted() -> void:
	if OS.is_debug_build():
		Counted.new().leave()


func left(object) -> void:
	var there := is_instance_valid(object)
	print("there " if there else "not there")
	if there:
		object.free()
