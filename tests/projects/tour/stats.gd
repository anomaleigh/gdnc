# A custom resource, saved as stats.tres and exported into the player.
class_name Stats
extends Resource

@export var max_health := 10
@export var armour := 1.5
@export var tags: Array[String] = []
@export var multipliers: Dictionary[String, float] = {}


func describe() -> String:
	return "max_health=%d armour=%.1f tags=%s multipliers=%s" % [max_health, armour, tags, multipliers]
