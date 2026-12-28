extends Node

@export var look: Resource

static var made: int = announce()


static func announce() -> int:
	print("bullet set up")
	return 1


func hits(other: Node) -> bool:
	return other is PreloadCircleEnemy
