# Preloads the script of stats.tres, which preloads that, and names the
# constant: in another order Godot itself fails or gives stats.tres no script.
extends RefCounted

const Stats = preload("res://own_resource/stats.gd")


static func use() -> Array:
	var other := Stats.new()
	other.power = 2
	return [other.power, other.seen.size(), Stats.constants(), Stats.BASE.power]
