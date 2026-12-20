# Cross-script native entry points must preserve GDScript integer overflow.
extends RefCounted

var bonus := 3


static func combine(a: int, b: int) -> int:
	return a + b


func score(value: int) -> int:
	return value * bonus - 1
