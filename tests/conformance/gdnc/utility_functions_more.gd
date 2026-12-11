# GDScript utility functions no other test calls (tools/feature_map.py).


func test():
	var code := 65
	var emoji: Variant = 0x1F600
	print(char(code), char(emoji), " ", ord("A"))
	converts()
	types_exist()
	print_debug("debug line ", 1)
	print_stack()
	show_stack()


func show_stack() -> void:
	print_stack()


# convert() and type_exists() each in a function of its own: in an exported
# game the interpreter reports convert() as nonexistent, a runtime error
# that ends only the function making the call.
func converts() -> void:
	var text := "12"
	var number := 3.7
	var to_int := TYPE_INT
	print(convert(text, to_int), " ", convert(number, TYPE_INT), " ", typeof(convert(number, TYPE_STRING)) == TYPE_STRING)
	var untyped: Variant = TYPE_FLOAT
	print(convert("2.5", untyped))


func types_exist() -> void:
	var names: Array[StringName] = [&"Node", &"NoSuchClass"]
	var resource: Variant = &"Resource"
	print(type_exists(names[0]), " ", type_exists(names[1]), " ", type_exists(resource))
	var as_string: Variant = "Node2D"
	var any: Variant = "held"
	any = type_exists(as_string)
	print(any, " ", typeof(any))
	any = type_exists(names[1])
	print(any)
