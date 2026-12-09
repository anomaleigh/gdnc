# Assigning to a typed dictionary needs exactly its key and value types.
func returns_typed(value: Variant) -> Dictionary[String, int]:
	return value


# The error ends only this function.
func assign_typed(p_untyped) -> void:
	var strict: Dictionary[String, int] = p_untyped
	print(strict)


func test():
	var loose: Dictionary[String, Variant] = {"a": "text"}
	var untyped = loose
	assign_typed(untyped)
	print(returns_typed(untyped))
	print("end")
