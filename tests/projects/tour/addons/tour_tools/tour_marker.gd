# A node type the addon registers in the editor; the game uses it too.
extends Node

@export var label := "marker"


func mark() -> String:
	return "marker '%s'" % label
