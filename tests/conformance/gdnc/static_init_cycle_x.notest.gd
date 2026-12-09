extends RefCounted
# Used by static_init_threads_cycle.gd: initialised after a slow dependency
# and static_init_cycle_y, which refers back to it.

const Slow = preload("res://gdnc/static_init_cycle_a_slow.notest.gd")
const Y = preload("res://gdnc/static_init_cycle_y.notest.gd")

static var x := 1 if Slow.done else 0
