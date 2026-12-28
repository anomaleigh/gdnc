# A scene whose script preloads another, whose script names the first: what is
# preloaded loads with it, not at its first use (a hitch in a game).
# Its helpers: preload_circle_enemy.notest.gd, preload_circle_bullet.notest.gd, preload_circle_look.notest.gd.


func test():
	print("test starts")
	var scene: PackedScene = load("res://gdnc/preload_circle_enemy.notest.tscn")
	print("loaded")
	var enemy: Node = scene.instantiate()
	print(enemy.shoot())
	enemy.free()
