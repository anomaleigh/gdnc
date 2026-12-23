# Loaded, then reloaded, by static_defaults.gd.
extends RefCounted


class Inner:
	static var text: String = "inner"
	static var numbers: Array[int] = [1, 2, 3]


static var first := Inner.text + "|" + str(Inner.numbers.size(), Inner.numbers.is_typed())
