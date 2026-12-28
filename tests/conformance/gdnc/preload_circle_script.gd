# As preload_circle_scene.gd, the first script loaded by its path.
# Its helpers: preload_circle_enemy.notest.gd, preload_circle_bullet.notest.gd, preload_circle_look.notest.gd.


func test():
	print("test starts")
	var script: Script = load("res://gdnc/preload_circle_enemy.notest.gd")
	print("loaded")
	var enemy: Node = script.new()
	print(enemy.shoot())
	enemy.free()
