# GDScript utility functions no other test calls (tools/feature_map.py).


func test():
	var code := 65
	var emoji: Variant = 0x1F600
	print(char(code), char(emoji), " ", ord("A"))
	var text := "12"
	var number := 3.7
	var to_int := TYPE_INT
	print(convert(text, to_int), " ", convert(number, TYPE_INT), " ", typeof(convert(number, TYPE_STRING)) == TYPE_STRING)
	var untyped: Variant = TYPE_FLOAT
	print(convert("2.5", untyped))
	var names: Array[StringName] = [&"Node", &"NoSuchClass"]
	var resource: Variant = &"Resource"
	print(type_exists(names[0]), " ", type_exists(names[1]), " ", type_exists(resource))
	print_debug("debug line ", 1)
	print_stack()
	show_stack()


func show_stack() -> void:
	print_stack()
