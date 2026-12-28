# Used by static_resource_lists.gd: the script of the board's tiles.
extends Resource

const Stock = preload("res://gdnc/static_resource_lists_stock.notest.gd")

@export var label: String = ""


func spare_label() -> String:
	return Stock.spare.label if Stock.spare != null else "no spare"
