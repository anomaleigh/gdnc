# Compiled scripts loaded first on worker threads
# (ResourceLoader.load_threaded_request()), as loading screens do, four at
# once sharing a dependency: each script's static initialisation runs once,
# and every thread sees it finished (the static variables set).
const PATHS: Array[String] = [
	"res://gdnc/threaded_load_a.notest.gd",
	"res://gdnc/threaded_load_b.notest.gd",
	"res://gdnc/threaded_load_c.notest.gd",
	"res://gdnc/threaded_load_d.notest.gd",
]


func test():
	for path in PATHS:
		ResourceLoader.load_threaded_request(path)
	var values := []
	for path in PATHS:
		var script: Script = ResourceLoader.load_threaded_get(path)
		values.append(script.table.size())
		values.append(script.table[2999])
	print(values)
