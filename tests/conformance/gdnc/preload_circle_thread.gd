# As preload_circle_scene.gd, loaded on another thread. (Not on the engine's
# pool, load_threaded_request(): Godot itself then hangs in one run in some
# hundred on a busy computer, whatever the scripts preload.)
# Its helpers: preload_circle_enemy.notest.gd, preload_circle_bullet.notest.gd, preload_circle_look.notest.gd.


func test():
	print("test starts")
	var thread := Thread.new()
	thread.start(func() -> Resource: return load("res://gdnc/preload_circle_enemy.notest.tscn"))
	var scene: PackedScene = thread.wait_to_finish()
	print("loaded")
	var enemy: Node = scene.instantiate()
	print(enemy.shoot())
	enemy.free()
