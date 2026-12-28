# A static variable that load()s resources whose own script uses the script
# holding the variable: each loads whole, as in GDScript, though the typed
# Array needs the resources' script before the list is made. Likewise where the
# resource is loaded by a third script, one the resources' script uses.
const Shelf = preload("res://gdnc/static_resource_lists_shelf.notest.gd")
const Board = preload("res://gdnc/static_resource_lists_board.notest.gd")


func test():
	for item in Shelf.items:
		print(item.title if item != null else "missing", " ", item.place() if item != null else -1)
	for tile in Board.tiles:
		print(tile.label if tile != null else "missing", " ", tile.spare_label() if tile != null else "")
	# One script object, however it was reached, with its path.
	var item_script: Script = load("res://gdnc/static_resource_lists_item.notest.gd")
	print(Shelf.Item == item_script, " ", Shelf.items.get_typed_script() == item_script, " ", Shelf.items[0].get_script() == item_script)
	print(item_script.resource_path, " ", ResourceLoader.has_cached(item_script.resource_path))
	print(Board.tiles.get_typed_script() == load("res://gdnc/static_resource_lists_tile.notest.gd"), " ", item_script.new().get_script() == item_script)
