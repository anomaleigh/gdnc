# Engine methods given objects of the parameter's class, which compiled code
# passes by pointer: nodes of engine and script classes, an int beside an
# object, a resource (reference-counted), results; a null object (the
# engine's error); and a freed object, which takes the call with Variants
# so that the engine reports it as the interpreter's call does.
class Piece extends Node:
	var worth := 3


func test():
	var parent := Node.new()
	var child := Node.new()
	var piece := Piece.new()
	parent.add_child(child)
	parent.add_child(piece)
	parent.move_child(piece, 0)
	print(parent.get_child_count(), " ", piece.get_index(), " ", parent.is_ancestor_of(child), " ", child.is_ancestor_of(parent))
	parent.remove_child(child)
	print(parent.get_child_count(), " ", child.get_parent() == null)

	var sprite := Sprite2D.new()
	var material := ShaderMaterial.new()
	sprite.set_material(material)
	print(sprite.get_material() == material, " ", material.get_reference_count())
	sprite.set_material(null)
	print(sprite.get_material() == null, " ", material.get_reference_count())
	sprite.free()

	var nothing: Node = null
	parent.add_child(nothing)
	var freed := Node.new()
	freed.free()
	parent.add_child(freed)
	print(parent.get_child_count())
	child.free()
	parent.free()
