# As preload_circle_scene.gd, entered from the scene that is preloaded: it is
# loading as the script that preloads it loads.
# Its helpers: preload_circle_enemy.notest.gd, preload_circle_bullet.notest.gd, preload_circle_look.notest.gd.


func test():
	print("test starts")
	var scene: PackedScene = load("res://gdnc/preload_circle_bullet.notest.tscn")
	print("loaded")
	var enemy := PreloadCircleEnemy.new()
	print(enemy.shoot())
	print(enemy.BULLET == scene)
	enemy.free()
