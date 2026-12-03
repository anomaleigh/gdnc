# Preloads h.gd; the inferred type of `s` needs h.gd's script to be valid.
extends RefCounted

const H = preload("res://h.gd")


func w() -> int:
	var s := H.new()
	return s.v()
