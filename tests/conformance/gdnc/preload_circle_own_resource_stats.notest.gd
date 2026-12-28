class_name PreloadCircleOwnResourceStats
extends Resource

const BASE = preload("res://gdnc/preload_circle_own_resource_stats.notest.tres")

static var made := _first()

@export var power := 1:
	set(value):
		power = value
		print("power set to ", value)


static func _first() -> int:
	print("stats static init")
	return 0


func _init() -> void:
	print("stats init")
