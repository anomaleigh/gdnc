# Two scripts referring to each other, first loaded on two threads at once
# (ResourceLoader.load_threaded_request()) while the first thread is still
# initialising another dependency: the interpreter initialises scripts on
# one thread at a time (GDScriptCache's lock), so the second thread waits
# for the first and neither hangs.
const X := "res://gdnc/static_init_cycle_x.notest.gd"
const Y := "res://gdnc/static_init_cycle_y.notest.gd"


func test():
	ResourceLoader.load_threaded_request(X)
	OS.delay_msec(100) # The first thread is in static_init_cycle_a_slow's.
	ResourceLoader.load_threaded_request(Y)
	var x: Script = ResourceLoader.load_threaded_get(X)
	var y: Script = ResourceLoader.load_threaded_get(Y)
	print(x.x, " ", y.y)
