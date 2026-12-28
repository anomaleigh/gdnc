# A cast that fails stops the function in a debug build; a release build goes
# on, with null for a script's class, the value itself for an engine class
# and the empty value of a builtin type. The casts Godot's release build
# crashes after are in failed_container_casts.gd.
class Item:
	var id := 1


func to_script(value: Variant) -> void:
	var item := value as Item
	print("script ", item)


func to_engine(value: Variant) -> void:
	var node = value as Node
	print("engine ", node)


func to_engine_typed(value: Variant) -> void:
	var node := value as Node
	print("typed ", node == null, " ", is_instance_valid(node))


# A property of what an untyped variable holds after the cast.
func read_after(value: Variant) -> void:
	var control = value as Control
	print("position ", control.position)
	control.position = Vector2(9, 9)
	print("position ", control.position, " ", control)


func to_number(value: Variant) -> int:
	var number := value as int
	print("number ", number + 1)
	return number + 2


func to_vector(value: Variant) -> void:
	print("vector ", (value as Vector2) * 2.0)


func to_text(value: Variant) -> void:
	var text := value as String
	print("text ", text.length())


func as_argument(value: Variant) -> void:
	print("argument ", count(value as Array))


func count(list: Array) -> int:
	return list.size()


func in_loop(values: Array) -> void:
	for value in values:
		var number := value as int
		print("loop ", number)


func test():
	to_script(5)
	to_script("text")
	to_engine(5)
	to_engine_typed("text")
	read_after(Rect2(1, 2, 3, 4))
	print(to_number(null))
	print(to_number([1]))
	to_vector(null)
	to_vector("text")
	to_text([1])
	as_argument(null)
	in_loop([1, null, 3])
	print("end")
