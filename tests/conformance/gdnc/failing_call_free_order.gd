# A failing call writes null in its result's slot before the function stops,
# so an object left there by the same statement goes before the variables.
class Told:
	var name := ""

	func _init(p_name: String) -> void:
		name = p_name

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed ", name)

	func typed(value: Told) -> Told:
		return value

	func by_super(wrong) -> void:
		var local := Told.new("variable")
		print([Told.new("first").name, super.get(wrong)].size(), local.name)


func engine_method(wrong) -> void:
	var local := Told.new("variable")
	print([Told.new("first").name, Told.new("second").get(wrong)].size(), local.name)


func script_function(wrong) -> void:
	var local := Told.new("variable")
	print([Told.new("first").name, Told.new("second").typed(wrong)].size(), local.name)


func untyped_base(any, wrong) -> void:
	var local := Told.new("variable")
	print([Told.new("first").name, any.typed(wrong)].size(), local.name)


func no_such_function(any) -> void:
	var local := Told.new("variable")
	print([Told.new("first").name, any.missing()].size(), local.name)


func engine_static(wrong) -> void:
	var local := Told.new("variable")
	print([Told.new("first").name, Image.load_from_file(wrong)].size(), local.name)


func own_function(wrong) -> void:
	var local := Told.new("variable")
	print([Told.new("first").name, own(wrong)].size(), local.name)


func own(value: Told) -> Told:
	return value


# Stops before the call: nothing is written.
func null_base(wrong: Object) -> void:
	var local := Told.new("variable")
	print([Told.new("first").name, wrong.get("x")].size(), local.name)


func test():
	print("--- engine method")
	engine_method(5)
	print("--- script function")
	script_function(5)
	print("--- untyped base")
	untyped_base(Told.new("base"), 5)
	print("--- no such function")
	no_such_function(Told.new("base"))
	print("--- engine static")
	engine_static([])
	print("--- own function")
	own_function(5)
	print("--- super")
	Told.new("self").by_super(5)
	if OS.is_debug_build(): # A release build of Godot crashes on it.
		print("--- null base")
		null_base(null)
	print("--- end")
