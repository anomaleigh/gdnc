# Preloads a scene whose script names this class: a circle.
class_name PreloadCircleEnemy
extends Node

const BULLET = preload("res://gdnc/preload_circle_bullet.notest.tscn")

static var shots: int = count()


static func count() -> int:
	print("enemy set up")
	return 0


func shoot() -> String:
	var bullet: Node = BULLET.instantiate()
	shots += 1
	var text := "%s %s %s %d" % [bullet.name, bullet.hits(self), bullet.look.size, shots]
	bullet.free()
	return text
