# Methods the engine calls by a plain name on an object of any class: a
# release build that strips names keeps these. (The texts here do not name
# them: a name in a text is kept anyway.)
extends RefCounted

class Owner:
	func get_rid() -> RID:
		print("asked for its ID")
		return RID()


class Typed extends Control:
	func _set_text(text: String, emit: bool) -> void:
		print("typed ", text, " ", emit)


class Shape extends Node3D:
	func get_meshes() -> Array:
		print("asked for its shapes")
		return []


func test():
	print(RID(Owner.new()))

	var root := (Engine.get_main_loop() as SceneTree).root
	var typed := Typed.new()
	typed.focus_mode = Control.FOCUS_ALL
	FeatureAutoload.add_child(typed)
	typed.grab_focus()
	root.push_text_input("hello")
	typed.free()

	var light := VoxelGI.new()
	FeatureAutoload.add_child(light)
	light.add_child(Shape.new())
	light.bake(light)
	light.free()
	print("done")
