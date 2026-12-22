# A typed variable keeps an object of another class in release builds. Its
# properties are then looked up by name, and are not found; as a property's
# value it is not of the setter's class, which takes null for it.
# In debug builds the assignment stops each function. A failed read of a typed
# value is not printed: compiled code stores the type's empty value for it, not
# null (docs/debugging.md, "Release builds after a runtime error").
extends Sprite2D


func read(object):
	var typed: Sprite2D = object
	var found: Variant = typed.texture
	print("read ", found)


func read_counted(object):
	var typed: Gradient = object
	var mode := typed.interpolation_mode
	print("read counted ", typeof(mode) >= 0)


func read_indexed(object):
	var typed: Control = object
	var left := typed.anchor_left
	print("read indexed ", typeof(left) >= 0)


func write(object):
	var typed: Sprite2D = object
	typed.offset = Vector2(3, 4)
	print("written")


func write_indexed(object):
	var typed: Control = object
	typed.offset_left = 3.0
	print("written indexed")


func add(object):
	var typed: Sprite2D = object
	typed.offset += Vector2(3, 4)
	print("added")


# The same line with an object of the right class, then of another, then a subclass.
func each(objects: Array):
	for object in objects:
		one(object)


func one(object):
	var typed: Node2D = object
	var there := typed.position
	print("each ", object is Node2D and there == Vector2(5, 6))


func value(object, sprite: Sprite2D):
	var typed: Texture2D = object
	sprite.texture = typed
	print("value ", sprite.texture)


func own_value(object):
	var typed: Texture2D = object
	texture = typed
	print("own value ", texture)


func test():
	var node := Node.new()
	var sprite := Sprite2D.new()
	var plain := Node2D.new()
	plain.position = Vector2(5, 6)
	sprite.position = Vector2(5, 6)
	read(node)
	read(sprite)
	read_counted(RefCounted.new())
	read_indexed(node)
	write(node)
	write_indexed(node)
	add(node)
	each([plain, node, sprite, plain, node, sprite])
	value(RefCounted.new(), sprite)
	value(Gradient.new(), sprite)
	own_value(RefCounted.new())
	print(node.get_class(), " ", node.get_child_count(), " ", sprite.offset)
	node.free()
	sprite.free()
	plain.free()
	print("done")
