# set_script() of a script whose engine class the object is not: refused
# with GDScript::instance_create()'s error, the object left without a
# script and the script's code not run. An object of a class derived from
# the script's is accepted.
const SpriteScript = preload("res://gdnc/set_script_native_type_helper.notest.gd")


func test():
	var node := Node.new()
	node.set_script(SpriteScript)
	print(node.get_script() == null)
	node.free()
	var sprite := Sprite2D.new()
	sprite.set_script(SpriteScript)
	print(sprite.get_script() == SpriteScript, " ", sprite.get("x"))
	sprite.free()
