# A script that preloads a scene, two scenes that use each other and the
# script (levels with a door to each other). Godot reports the circle and loads
# them; the compiler of 1.0.0-rc7 followed it without end and crashed.
const Door := preload("scene_circle_door.notest.gd")


func test():
	var level := Door.HOME.instantiate()
	print(level.name, " ", level is Door, " ", level.get_script() == Door)
	print(level.target != null)
	level.free()
