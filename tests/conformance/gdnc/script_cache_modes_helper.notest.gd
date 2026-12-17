# The script script_cache_modes.gd loads again in every cache mode.
static var state := 1


static func _static_init() -> void:
	print("static init, state ", state)
	# Already being compiled: nothing more happens.
	print(ResourceLoader.load("res://gdnc/script_cache_modes_helper.notest.gd", "", ResourceLoader.CACHE_MODE_IGNORE).resource_path)


func read() -> int:
	return state


func wait(signaled: Signal) -> void:
	await signaled
	print("resumed")
