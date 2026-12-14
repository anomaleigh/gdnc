# Depends on a script whose own dependency does not load in an exported game.
extends RefCounted

const Dependent = preload("res://gdnc/depended_failure_b.notest.gd")

static var mark := 3


static func mark_of() -> int:
	return mark
