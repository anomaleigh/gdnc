# A freed object given to an engine method or property that takes an object:
# the engine gets null for it, and the script the error. Godot reads the freed
# object's class to find that out, and can crash; so this checks itself.
extends Node


class Keeper:
	extends Node
	var kept
	func keep(what) -> void: kept = what


signal told(what)
var heard := 0


func check(ok: bool, what: String) -> void:
	if ok:
		print("ok ", what)
	else:
		OS.crash("wrong: " + what)


func gone() -> Variant:
	var made := Node.new()
	made.free()
	return made


# Frees itself as a loop over it begins (debug builds refuse).
class Walker:
	extends Object
	func _iter_init(_state: Array) -> bool:
		free()
		return true
	func _iter_next(_state: Array) -> bool: return false
	func _iter_get(_state) -> int: return 7


func hear(_what) -> void: heard += 1


func typed_method(to: Node) -> void:
	var freed := Node.new()
	freed.free()
	to.add_child(freed)


func untyped_argument(to: Node) -> void:
	to.add_child(gone())


func untyped_receiver(to) -> void:
	to.add_child(gone())


func by_name(to) -> void:
	to.call("add_child", gone())


func second_argument(to: Node, child: Node) -> void:
	var freed = gone()
	to.add_child(child)
	child.reparent(freed)


func result(to: Node) -> Variant:
	return to.is_ancestor_of(gone())


func static_method() -> void:
	print(Tween.interpolate_value(0, 1, 0.5, 1.0, Tween.TRANS_LINEAR, Tween.EASE_IN), " ", PropertyTweener.new() != null)


func typed_property(to: Node) -> void:
	var freed := Node.new()
	freed.free()
	to.owner = freed


func untyped_property(to: Node) -> void:
	to.owner = gone()


func untyped_both(to) -> void:
	to.owner = gone()


func own_property() -> void:
	owner = gone()


func set_by_name(to) -> void:
	to.set("owner", gone())


func set_by_index(to) -> void:
	to["owner"] = gone()


func set_by_called_name(to) -> void:
	to.call("set", "owner", gone())


# These take any value, a freed object too.
func allowed(to) -> void:
	to.set_meta("m", gone())
	check(to.has_meta("m"), "set_meta")
	told.connect(hear)
	told.emit(gone())
	emit_signal("told", gone())
	check(heard == 2, "signals")
	var keeper := Keeper.new()
	keeper.keep(gone())
	check(typeof(keeper.kept) == TYPE_OBJECT and not is_instance_valid(keeper.kept), "script method")
	keeper.kept = 1
	keeper.set("kept", gone())
	check(typeof(keeper.kept) == TYPE_OBJECT, "script variable by name")
	keeper.kept = 1
	keeper.call("keep", gone())
	check(typeof(keeper.kept) == TYPE_OBJECT, "script method by name")
	keeper.free()


# The engine asks an object given for a RID for its own.
func as_rid(space: RID) -> RID:
	return space


func rids() -> void:
	PhysicsServer2D.area_get_space(gone())
	var area := Area2D.new()
	area.free()
	PhysicsServer2D.area_get_space(area)


func rid_variable() -> void:
	var rid: RID = gone()
	check(not rid.is_valid(), "RID variable")


func rid_parameter() -> void:
	check(not as_rid(gone()).is_valid(), "RID parameter")


func rid_made() -> void:
	check(not RID(gone()).is_valid(), "RID()")


func loop_over_freed() -> void:
	var walker = Walker.new()
	for step in walker:
		print("step")


func test():
	var parent := Node.new()
	var child := Node.new()
	typed_method(parent)
	check(parent.get_child_count() == 0, "typed method")
	untyped_argument(parent)
	check(parent.get_child_count() == 0, "untyped argument")
	untyped_receiver(parent)
	check(parent.get_child_count() == 0, "untyped receiver")
	by_name(parent)
	check(parent.get_child_count() == 0, "by name")
	second_argument(parent, child)
	check(child.get_parent() == parent, "second argument")
	check(not result(parent), "result")
	static_method()
	for write: Callable in [typed_property, untyped_property, untyped_both, set_by_name, set_by_index, set_by_called_name]:
		child.owner = parent
		write.call(child)
		check(child.owner == null, write.get_method())
	own_property()
	check(owner == null, "own property")
	rids()
	print("ok RID arguments")
	rid_variable()
	rid_parameter()
	rid_made()
	loop_over_freed()
	print("ok loop")
	allowed(parent)
	parent.free()
	print("end")
