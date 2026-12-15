# floori(), ceili() and roundi() of an int past 2^53, which a float cannot
# hold: the engine converts it to a float, rounding it (past int's range,
# for the largest), except in Godot's release builds for 32-bit x86 Linux,
# where GCC leaves the conversion out and the int comes back whole. Typed,
# untyped, constant and called through a Callable.
const BIG := 9007199254740993
const TOP := 9223372036854775807


func test():
	var big: int = BIG
	var top: int = TOP
	print("typed ", floori(big), " ", ceili(big), " ", roundi(big), " ", floori(top), " ", ceili(top), " ", roundi(top))
	for value in [BIG, -BIG, TOP, -TOP - 1, 9007199254740992.0, 2.5, -2.5, true]:
		print("untyped ", value, " ", floori(value), " ", ceili(value), " ", roundi(value))
	print("constant ", floori(BIG), " ", ceili(BIG), " ", roundi(BIG), " ", floori(TOP), " ", ceili(TOP), " ", roundi(TOP))
	print("callable ", [big, top].map(floori), " ", [big, top].map(ceili), " ", [big, top].map(roundi))
	var rounded: float = big
	print("float ", floori(rounded), " ", ceili(rounded), " ", roundi(rounded))
