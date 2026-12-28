# A resource script that preloads a resource with that same script, loaded
# because this one names it: Godot loads the resource before the script is
# compiled, so none of its code runs as it loads.
# Its helpers: preload_circle_own_resource_stats.notest.gd.


func test():
	print("test starts")
	var stats := PreloadCircleOwnResourceStats.new()
	print(stats.power)
