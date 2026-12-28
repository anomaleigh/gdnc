class_name PreloadCircleKeptNode
extends Node2D
const SCENE = preload("res://gdnc/preload_circle_kept.notest.tscn")
@export var note: PreloadCircleKeptNote
func _init() -> void:
	print("node made")
