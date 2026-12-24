# A read of a missing key leaves the temporary it would fill as it was, and a
# release build goes on with what that holds. Godot clears an untyped
# temporary at the end of each statement, whatever container the statement
# put there (typed ones and packed arrays share those temporaries), so the
# read gives null and not a container of an earlier statement.
func after_typed_dictionary(d: Dictionary) -> void:
	var made: Dictionary[int, int] = {1: 1}
	made[2] = 2
	print(d["missing"])


func after_typed_array(d: Dictionary) -> void:
	var made: Array[int] = [1, 2]
	made.append(3)
	print(d["missing"])


func after_packed_array(d: Dictionary) -> void:
	var made := PackedInt32Array([1, 2])
	made.append(3)
	print(d["missing"])


func after_packed_strings(d: Dictionary) -> void:
	var made := "a,b".split(",")
	made.append("c")
	print(d["missing"])


func after_nested(d: Dictionary) -> void:
	for i in 2:
		var made: Array[Dictionary] = [{i: i}]
		var packed := PackedVector2Array([Vector2(i, i)])
		made.clear()
		packed.clear()
	print(d["missing"])


func after_an_argument(d: Dictionary) -> void:
	print(PackedByteArray([1, 2]).size())
	print(d["missing"])


func test():
	var d := {"here": 1}
	after_typed_dictionary(d)
	after_typed_array(d)
	after_packed_array(d)
	after_packed_strings(d)
	after_nested(d)
	after_an_argument(d)
