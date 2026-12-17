# The script script_cache_modes.gd first loads ignoring the cache.
static var state := 1


static func _static_init() -> void:
	print("static init, state ", state)


func read() -> int:
	return state


func wait(signaled: Signal) -> void:
	await signaled
	print("resumed")
