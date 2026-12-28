# A resource loaded on a thread of the engine's pool, whose script preloads
# another that has the same script, read in a setter as they load: the read
# must not load that one again, inside itself, without end. (What the constant
# holds is not compared: Godot loads it without its script here, and GDNC with
# it.) Interpreted, it loads on a thread of its own: on the pool's, Godot
# itself hangs now and then (preload_circle_thread.gd).
const Stats = preload("res://gdnc/preload_own_thread_stats.notest.gd") # First: Godot fails to load OTHER before it.
const OTHER := "res://gdnc/preload_own_thread_other.notest.tres"


func test():
	var stats: Stats
	if not OS.has_feature("gdnc"): # Not an export with compiled scripts.
		var thread := Thread.new()
		thread.start(func() -> Resource: return load(OTHER))
		stats = thread.wait_to_finish()
	else:
		ResourceLoader.load_threaded_request(OTHER)
		while ResourceLoader.load_threaded_get_status(OTHER) == ResourceLoader.THREAD_LOAD_IN_PROGRESS:
			OS.delay_msec(1)
		stats = ResourceLoader.load_threaded_get(OTHER)
		OS.delay_msec(100) # Godot may crash quitting as the pool ends a load.
	print(stats.power, " ", stats.reads)
	stats.power = 2
	print(stats.power, " ", stats.reads)
