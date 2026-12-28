# A script that preloads its own scene, loaded because this one names it: the
# scene, and what it uses, loads with it and has its script.
# Its helpers: preload_circle_own_unit.notest.gd, preload_order_resource.notest.gd.


func test():
	print("test starts")
	var unit := PreloadCircleOwnUnit.make()
	print(unit.label.label)
	print(unit is PreloadCircleOwnUnit)
	unit.free()
