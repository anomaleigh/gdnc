extends RefCounted
# Used by static_init_threads_cycle.gd: refers back to static_init_cycle_x.

const X = preload("res://gdnc/static_init_cycle_x.notest.gd")

static var y := 2
