# Assigning a value a script's static variable cannot hold, through the
# script (`Holder.count = value`): OPCODE_SET_NAMED's error, the value's type
# named as _get_var_type() names it ("Node", "Array[int]"); a release build
# goes on, the variable unchanged.
class Holder:
	static var count := 1
	static var names: Array[String] = []


# Each error ends only its own function.
func set_count(p_value) -> void:
	Holder.count = p_value
	print("set")


func set_names(p_value) -> void:
	Holder.names = p_value
	print("set")


func test():
	var node = Node.new()
	set_count(node)
	print("count ", Holder.count)
	var ints = Array([1], TYPE_INT, &"", null)
	set_names(ints)
	print("names ", Holder.names)
	node.free()
	print("end")
