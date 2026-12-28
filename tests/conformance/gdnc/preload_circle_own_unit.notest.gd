class_name PreloadCircleOwnUnit
extends Node

const SCENE = preload("res://gdnc/preload_circle_own_unit.notest.tscn")

static var made := _first()

@export var label: Resource


static func _first() -> int:
	print("unit static init")
	return 0


static func make() -> PreloadCircleOwnUnit:
	made += 1
	return SCENE.instantiate()
