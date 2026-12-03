# Preloads dependency.gd, which is compiled in full as part of compiling this script.
extends RefCounted

const Dependency := preload("res://dependency.gd")


func volume() -> int:
	return Dependency.volume()
