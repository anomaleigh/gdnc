extends RefCounted

const BASE_RESOURCE = preload("res://gdnc/preload_order_base.notest.tres")
const BASE_ERROR = posmod(1, 0)


static func _static_init() -> void:
	print("base static init")
