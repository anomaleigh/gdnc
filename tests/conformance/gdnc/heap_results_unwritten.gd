# Array, Dictionary and NodePath results of calls and property reads that
# write none (gdnc::ResultSlot holds null data until the method writes): a
# null receiver, whose call is an error (debug builds only: Godot's release
# builds crash there, interpreted too), and an object whose script has a
# _get(), read by name instead.
extends Node


class Hooked extends Polygon2D:
	func _get(property: StringName) -> Variant:
		return "hook" if property == &"made_up" else null


class HookedRemote extends RemoteTransform2D:
	func _get(property: StringName) -> Variant:
		return 3 if property == &"made_up" else null


func null_array(node: Node) -> Array:
	print("array")
	var children := node.get_children()
	print("not reached")
	return children


func null_dictionary(tween: RegExMatch) -> Dictionary:
	print("dictionary")
	var names := tween.get_names()
	print("not reached")
	return names


func null_path(remote: RemoteTransform2D) -> NodePath:
	print("path")
	var path := remote.remote_path
	print("not reached")
	return path


func read(shape: Polygon2D, remote: RemoteTransform2D) -> void:
	for i in 2:
		var polygons := shape.polygons
		polygons.append(i)
		var path := remote.remote_path
		print(polygons, " ", shape.polygons.size(), " ", path, " ", path.is_empty())


func test():
	var shape := Polygon2D.new()
	shape.polygons = [PackedInt32Array([0, 1, 2])]
	var hooked := Hooked.new()
	hooked.polygons = [PackedInt32Array([3])]
	var remote := RemoteTransform2D.new()
	var hooked_remote := HookedRemote.new()
	hooked_remote.remote_path = ^"../Hooked"
	read(shape, remote)
	read(hooked, hooked_remote)
	read(shape, hooked_remote)
	print(hooked.get("made_up"), " ", hooked_remote.get("made_up"))
	shape.free()
	hooked.free()
	remote.free()
	hooked_remote.free()
	if OS.is_debug_build():
		print(null_array(null))
		print(null_dictionary(null))
		print(null_path(null))
