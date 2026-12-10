# Engine methods returning objects, called by pointer
# (gdnc::object_result()): node results and null ones, a raw Object result
# holding a RefCounted, Ref results with and without a target (the
# reference the Ref leaves must go: the object is freed when the
# interpreter frees it), a target reused across types, and a Ref result
# replacing the last reference to the target's old object, and the IDs
# results hold (found again, and invalid once the object is freed).
extends Node


class Noisy:
	extends RefCounted
	var label := ""

	func _init(p_label: String):
		label = p_label

	func _notification(what):
		if what == NOTIFICATION_PREDELETE:
			print("freed ", label)


func test():
	var parent := Node.new()
	var child := Node.new()
	child.name = "Child"
	parent.add_child(child)
	var found = parent.get_child(0)
	var by_path = parent.get_node_or_null("Child")
	var missing = parent.get_node_or_null("Missing")
	var up = child.get_parent()
	var none = parent.get_parent()
	print(found == child, " ", by_path == child, " ", missing, " ", up == parent, " ", none, " ", typeof(none))
	parent.get_child(0) # Result unused.
	var reused = 5
	reused = child.get_parent()
	print(reused == parent)
	reused = parent.get_parent()
	print(reused, " ", typeof(reused))

	var holder := Object.new()
	var image := Image.create_empty(2, 2, false, Image.FORMAT_RGBA8)
	var copy = image.get_region(Rect2i(0, 0, 1, 1))
	print(copy.get_size(), " ", copy.get_reference_count())
	var objects := Performance.get_monitor(Performance.OBJECT_COUNT)
	image.get_region(Rect2i(0, 0, 1, 1)) # Ref result unused: freed at once.
	print("objects left: ", Performance.get_monitor(Performance.OBJECT_COUNT) - objects)
	var texture = ImageTexture.create_from_image(image)
	print(texture.get_reference_count(), " ", texture.get_image().get_reference_count())
	var resource = texture.duplicate()
	print(resource.get_reference_count(), " ", resource is ImageTexture)
	resource = image.get_region(Rect2i(0, 0, 1, 1))
	print(resource.get_reference_count(), " ", resource is Image)

	var noisy := Noisy.new("held by meta")
	holder.set_meta("noisy", noisy)
	noisy = null
	var back = holder.get_meta("noisy")
	print(back.label)
	back = null
	holder.remove_meta("noisy")
	print("after remove")

	var script = get_script()
	print(script != null)
	var main_loop = Engine.get_main_loop()
	print(main_loop is SceneTree)
	var single = Engine.get_singleton("Engine")
	print(single == Engine)

	var again = parent.get_child(0)
	print(again.get_instance_id() == child.get_instance_id(), " ", instance_from_id(again.get_instance_id()) == child)
	var region = image.get_region(Rect2i(0, 0, 1, 1))
	print(instance_from_id(region.get_instance_id()) == region, " ", is_instance_valid(region))
	var doomed := Node.new()
	parent.add_child(doomed)
	var doomed_result = parent.get_child(1)
	print(is_instance_valid(doomed_result))
	doomed.free()
	print(is_instance_valid(doomed_result))

	holder.free()
	parent.free()
	print("end")
