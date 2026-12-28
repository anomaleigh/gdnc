# A scene whose script preloads the scene itself stays loaded, as the script's
# constant holds it: another load gives the same resources, with the changes
# the game made to them.
# Uses preload_circle_kept_node.notest.gd.
# Uses preload_circle_kept_note.notest.gd.
# Uses preload_circle_kept_room.notest.gd.
# Uses preload_circle_kept_door.notest.gd.
const SCENE = "res://gdnc/preload_circle_kept.notest.tscn"
const ROOM = "res://gdnc/preload_circle_kept_room.notest.tscn"
const DOOR = "res://gdnc/preload_circle_kept_door.notest.tscn"

func test():
	var first = load(SCENE).instantiate()
	print(ResourceLoader.has_cached(SCENE))
	first.note.power = 7
	first.free()
	print("again")
	var second = load(SCENE).instantiate()
	print(second.note.power)
	second.free()
	load(ROOM).instantiate().free()
	print(ResourceLoader.has_cached(ROOM), " ", ResourceLoader.has_cached(DOOR))
	load(DOOR).instantiate().free()
	print(ResourceLoader.has_cached(ROOM), " ", ResourceLoader.has_cached(DOOR))
