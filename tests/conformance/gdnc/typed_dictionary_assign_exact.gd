# Assigning to a typed dictionary needs exactly its key and value types.
func returns_typed(value: Variant) -> Dictionary[String, int]:
	return value


func test():
	var loose: Dictionary[String, Variant] = {"a": "text"}
	var untyped = loose
	var strict: Dictionary[String, int] = untyped
	print(strict)
	print(returns_typed(untyped))
	print("end")
