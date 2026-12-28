# Extends a script that does not load in an exported game.
class_name FailedScriptChild
extends FailedScriptTools

static var own := 4


static func own_icon() -> String:
	return "own " + icon("y")


static func base_count() -> int:
	return count


static func plain() -> int:
	return 9


func from_instance() -> String:
	return icon("z")
