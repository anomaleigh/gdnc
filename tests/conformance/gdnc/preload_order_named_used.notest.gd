class_name PreloadOrderNamed_used
extends Node
const SCENE = preload("res://gdnc/preload_order_named_used.notest.tscn")
@export var part: Resource
static var made: int = note()


static func note() -> int:
	print("statics of used")
	return 1


func knows(other: Variant) -> bool:
	return other is PreloadOrderNamed_used_by
