extends RefCounted
# Used by threaded_load.gd: static initialisation reading another script's.

const Factor = preload("res://gdnc/threaded_load_factor.notest.gd")

static var table: Array = _build()


static func _build() -> Array:
	var out := []
	for i in 3000:
		out.append(i * Factor.factor)
	return out
