# As preload_circle_scene.gd, the first script loaded because this one names it.
# Its helpers: preload_circle_enemy.notest.gd, preload_circle_bullet.notest.gd, preload_circle_look.notest.gd.


func test():
	print("test starts")
	var enemy := PreloadCircleEnemy.new()
	print("made")
	print(enemy.shoot())
	enemy.free()
