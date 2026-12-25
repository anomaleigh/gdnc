# The script of named.tres, loaded by its script's constant as a setter first
# reads it. The load runs the setter, which reads the constants being loaded:
# the resource itself, or null where only the engine can reach it yet
# (docs/debugging.md). Never the same load again inside itself, which aborted
# the game, and never null once it is loaded.
class_name OwnResource
extends Resource

const BASE := preload("res://own_resource/named.tres")
const LISTED := [preload("res://own_resource/named.tres"), 2]
const NAMED := {"base": preload("res://own_resource/named.tres")}

var seen := []
@export var power := 1:
	set(value):
		power = value
		seen.append(BASE == null or BASE == self)
		seen.append(LISTED[0] == null or LISTED[0] == self)
		seen.append(NAMED["base"] == null or NAMED["base"] == self)


static func constants() -> Array:
	return [BASE.power, BASE.seen, LISTED[0] == BASE, LISTED[1], NAMED["base"] == BASE, is_same(LISTED, LISTED)]
