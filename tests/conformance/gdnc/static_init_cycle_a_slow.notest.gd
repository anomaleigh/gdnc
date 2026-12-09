extends RefCounted
# Used by static_init_threads_cycle.gd: a dependency slow to initialise,
# first in static_init_cycle_x's order.

static var done := _slow()


static func _slow() -> bool:
	OS.delay_msec(400)
	return true
