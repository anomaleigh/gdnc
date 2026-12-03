# A RefCounted helper, used to exercise one compiled script calling another.
# tests/emit/spike1/script_0.cpp is the C++ `gdnc emit` generates from it.
extends RefCounted

var total := 0


func add(n: int) -> int:
	total += n
	return total
