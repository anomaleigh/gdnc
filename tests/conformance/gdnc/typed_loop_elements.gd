# Loops over typed arrays into variables of the element type, which read
# each element in place: ints, floats, bools, value types, Strings,
# StringNames and objects, through an untyped variable as well, and in a
# coroutine, whose loop keeps its element in its frame.
class Item:
	var id := 0


signal step


func walk_values() -> String:
	var out := ""
	var cells: Array[Vector2i] = [Vector2i(1, 2), Vector2i(-3, 4)]
	for cell: Vector2i in cells:
		out += str(cell + Vector2i.ONE) + " "
	var colors: Array[Color] = [Color.RED, Color(0.5, 0.25, 1, 0.5)]
	for color: Color in colors:
		out += str(color.inverted()) + " "
	var boxes: Array[Rect2] = [Rect2(1, 2, 3, 4)]
	for box: Rect2 in boxes:
		out += str(box.get_center()) + " "
	var ints: Array[int] = [3, -7, 1 << 40]
	for n: int in ints:
		out += str(n * 2) + " "
	var floats: Array[float] = [0.5, -2.25]
	for f: float in floats:
		out += str(f * 2) + " "
	var flags: Array[bool] = [true, false]
	for flag: bool in flags:
		out += str(not flag) + " "
	return out


func walk_heap() -> String:
	var out := ""
	var words: Array[String] = ["a", "bc"]
	for word: String in words:
		word += "!"
		out += word + " "
	out += str(words) + " "
	var names: Array[StringName] = [&"x", &"y"]
	for name: StringName in names:
		out += name + " "
	var items: Array[Item] = [Item.new(), null]
	items[0].id = 5
	for item: Item in items:
		out += ("null" if item == null else str(item.id)) + " "
	var dicts: Array[Dictionary] = [{ 1: 2 }]
	for d: Dictionary in dicts:
		d[3] = 4
	out += str(dicts) + " "
	for v in ints_of(3):
		out += str(typeof(v)) + " "
	return out


func ints_of(count: int) -> Array[int]:
	var result: Array[int] = []
	for i in count:
		result.append(i)
	return result


func walk_suspended() -> int:
	var total := 0
	var cells: Array[Vector2i] = [Vector2i(1, 2), Vector2i(3, 4)]
	for cell: Vector2i in cells:
		await step
		total += cell.x * cell.y
	return total


func test():
	print(walk_values())
	print(walk_heap())
	var walker := func(): print(await walk_suspended())
	walker.call()
	step.emit()
	step.emit()
