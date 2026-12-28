# As failed_casts.gd, the casts after which Godot's release build crashes: it
# leaves null in a variable typed as an Array, a Dictionary or a packed array.
# Compiled code goes on with an empty one.
func to_array(value: Variant) -> void:
	var list := value as Array
	print("array ", list, " ", list.size())


func to_dictionary(value: Variant) -> int:
	print("dictionary ", (value as Dictionary).size())
	return 3


func to_packed(value: Variant) -> void:
	var packed := value as PackedInt32Array
	packed.append(1)
	print("packed ", packed)


func in_loop(values: Array) -> void:
	for value in values:
		var list := value as Array
		print("loop ", list.size())


func freed_to_engine(value: Variant) -> void:
	var node := value as Node
	print("never ", node)


func freed_to_builtin(value: Variant) -> void:
	var number := value as int
	print("freed ", number)


func test():
	to_array(null)
	to_array(5)
	print(to_dictionary(null))
	to_packed(null)
	in_loop([[1, 2], null, [3]])
	var node := Node.new()
	node.free()
	freed_to_engine(node)
	freed_to_builtin(node)
	print("end")
