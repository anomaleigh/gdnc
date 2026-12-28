class_name PreloadOrderNamed_base
extends Node
const SCENE = preload("res://gdnc/preload_order_named_base.notest.tscn")
@export var part: Resource
static var made: int = note()


static func note() -> int:
	print("statics of base")
	return 1


func knows(other: Variant) -> bool:
	return other is PreloadOrderNamed_base_by
