# A typed-container return refused (the check of typed_container_checks.gd,
# against an empty container of the type): the function stops with its
# return type's empty value. Set aside in release (TYPED_SLOT): Godot's
# release interpreter returns null there.


func give_ints(values) -> Array[int]:
	return values


func give_scores(values) -> Dictionary[String, int]:
	return values


func test():
	print(give_ints([1, 2]))
	print(give_scores({ "a": 1 }))
	var ints: Array[int] = [3]
	print(give_ints(ints))
	print("end")
