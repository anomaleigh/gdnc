# Used by static_resource_lists.gd: the script of the shelf's items.
extends Resource

const Shelf = preload("res://gdnc/static_resource_lists_shelf.notest.gd")

@export var title: String = ""


func place() -> int:
	return Shelf.items.find(self)
