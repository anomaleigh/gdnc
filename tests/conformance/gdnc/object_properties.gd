# Engine properties holding objects, read and written through their getter
# and setter: Ref properties (texture, mesh, material_override) and raw ones
# (owner), null values, values of a subclass of the property's class, the
# reference counts left (a Ref getter's reference passes to the value), an
# owner's own properties (self), an object whose script has _get/_set, and
# a freed object written (the lookup reports it).
extends Node


class OwnSprite:
	extends Sprite2D

	func swap(p_texture: Texture2D) -> Texture2D:
		var old = texture
		texture = p_texture
		return old

	func adopt(p_owner: Node):
		owner = p_owner
		print(owner == p_owner)


class Hooked:
	extends Sprite2D

	func _get(p_name):
		if p_name == &"texture":
			return "hooked"
		return null


func make_texture() -> ImageTexture:
	return ImageTexture.create_from_image(Image.create_empty(2, 2, false, Image.FORMAT_RGBA8))


func test():
	var sprite := Sprite2D.new()
	print(sprite.texture, " ", typeof(sprite.texture))
	var texture := make_texture()
	sprite.texture = texture
	print(texture.get_reference_count())
	var back = sprite.texture
	print(back == texture, " ", texture.get_reference_count())
	var typed: Texture2D = sprite.texture
	print(typed == texture, " ", texture.get_reference_count())
	back = null
	typed = null
	print(texture.get_reference_count())
	sprite.texture = null
	print(sprite.texture, " ", texture.get_reference_count())

	var mesh_instance := MeshInstance3D.new()
	var mesh := BoxMesh.new()
	mesh_instance.mesh = mesh
	mesh_instance.material_override = StandardMaterial3D.new()
	print(mesh_instance.mesh == mesh, " ", mesh_instance.material_override is StandardMaterial3D, " ", mesh.get_reference_count())
	mesh_instance.mesh = mesh_instance.mesh
	print(mesh.get_reference_count())

	var parent := Node.new()
	var child := Node.new()
	parent.add_child(child)
	child.owner = parent
	print(child.owner == parent)
	var none = parent.owner
	print(none, " ", typeof(none))

	var own := OwnSprite.new()
	own.texture = texture
	var old = own.swap(make_texture())
	print(old == texture, " ", own.texture != texture, " ", texture.get_reference_count())
	parent.add_child(own)
	own.adopt(parent)

	var hooked := Hooked.new()
	hooked.texture = texture
	print(hooked.texture)

	var gone := Node.new()
	gone.free()
	set_freed(child, gone)
	print(child.owner == parent)
	adopt_freed(own, gone)
	print(own.owner == parent)

	hooked.free()
	mesh_instance.free()
	sprite.free()
	parent.free()
	print("end")


# Untyped, so the error is the property's, not the call's.
func set_freed(p_node: Node, p_owner):
	p_node.owner = p_owner # Runtime error: freed instance.
	print("not reached")


# A freed object for a typed parameter: the call's error, which ends only
# this function.
func adopt_freed(p_own: OwnSprite, p_gone) -> void:
	p_own.adopt(p_gone) # Runtime error: freed instance.
	print("not reached")
