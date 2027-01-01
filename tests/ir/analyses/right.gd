# Names left.gd, which names this script: their analyses hold each other.
extends "res://base.gd"

const Other := preload("res://left.gd")


func other() -> Other:
	return null


func far_value() -> int:
	return other().other().other().value()
