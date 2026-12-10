# An object adder.gd's release_sum() frees three at a time:
# tools/debugger_check.py sets a breakpoint on the line below by number,
# reached for the second of each three, so keep it where it is.
extends RefCounted

static var freed := 0


func _notification(what: int) -> void:
	if what == NOTIFICATION_PREDELETE:
		freed += 1
		if freed % 3 == 2:
			var second := true
