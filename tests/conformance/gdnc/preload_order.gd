# Loading a script loads what it preloads, as GDScript's analyser does,
# then the scripts it depends on, in the order it names them (not their
# names' order), each with its own preloads, load errors and
# static initialisation, before its own static initialisation. A scene whose
# own script preloads it is the scene being loaded. Its helpers' scripts:
# preload_order_resource.notest.gd, preload_order_scene.notest.gd.
extends "res://gdnc/preload_order_base.notest.gd"

const Second = preload("res://gdnc/preload_order_second.notest.gd")
const OWN_ERROR = posmod(3, 0)
const First = preload("res://gdnc/preload_order_first.notest.gd")
const OWN_RESOURCE = preload("res://gdnc/preload_order_own.notest.tres")
const SCENE = preload("res://gdnc/preload_order_scene.notest.tscn")


static func _static_init() -> void:
	print("own static init")


func test():
	print("test starts")
	var node: Node = SCENE.instantiate()
	print(node.OWN_SCENE == SCENE)
	node.free()
