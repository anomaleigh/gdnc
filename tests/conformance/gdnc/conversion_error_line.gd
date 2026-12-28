# Converting a value to a Color, Quaternion or RID runs engine code that may
# print an error, or call an object's get_rid(): the backtrace under it names
# the line, also where the line does nothing else.
extends RefCounted

class Owner:
	func get_rid() -> RID:
		push_warning("asked")
		return RID()


func returned(value) -> Color:
	return value


func turned(value) -> Quaternion:
	return value


func given(value) -> RID:
	return value


func assigned(value) -> void:
	var color: Color
	var turn: Quaternion
	var id: RID

	color = value[0]

	color = value[0] if value else Color.RED
	var first = value[0]
	var second = value[1]
	var third = value[2]
	print("read")

	color = first

	turn = second

	id = third

	var declared: Color = first
	print(color, turn, id, declared)


func looped(values: Array) -> void:
	for color: Color in values:
		print(color)


func from_text(text: String, skewed: Basis) -> void:
	print("typed")
	var color: Color = str_to_var(var_to_str(text))
	var turn: Quaternion = skewed
	print(color, turn)


func test():
	var skewed := Basis(Vector3(1, 2, 3), Vector3(0, 1, 0), Vector3(0, 0, 1))
	print(returned("no such colour"))
	print(returned("#12"))
	print(turned(skewed))
	print(given(Owner.new()))
	assigned(["neither", skewed, Owner.new()])
	looped(["red", "nor this"])
	from_text("not this", skewed)
	print("done")
