# `in` with a freed object on the right. The interpreter evaluates it with
# the validated evaluator of the operand types the place's first run saw
# (OPCODE_OPERATOR caches it; typed objects are not built-in types, so they
# take the same opcode): that one reports "Invalid base object for 'in'."
# as an engine error and gives false. Where the types differ from the
# first run's, Variant::evaluate() stops the function instead. Found
# through tools/fuzz.py's shift case (the same opcode).
func test():
	var o = Node.new()
	var key = "name"
	var name_key = &"name"
	print(key in o, " ", name_key in o)
	o.free()
	print(key in o)
	print(name_key in o)
	# Typed operands: objects are not built-in types, so the same opcode.
	var typed_key: String = "name"
	var node: Node = Node.new()
	node.free()
	print(typed_key in node)
	# A place whose first run saw a Dictionary: a freed object there is
	# evaluated by Variant::evaluate(), which stops the function.
	for base in [{"name": 1}, o]:
		print(key in base)
	print("not reached")
