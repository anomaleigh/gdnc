# Array.size() and Array.is_empty() read the size in place
# (gdnc::array_size() in bridge/src/gdnc_runtime.h).
const CONSTANT := [1, 2, 3]


func test() -> void:
	var typed: Array[int] = []
	var plain := []
	print(typed.size(), " ", typed.is_empty(), " ", plain.size(), " ", plain.is_empty())
	for i in 5:
		typed.append(i)
		plain.push_back(typed)
	print(typed.size(), " ", typed.is_empty(), " ", plain.size(), " ", plain.is_empty())
	typed.resize(100)
	plain.clear()
	print(typed.size(), " ", plain.size(), " ", plain.is_empty(), " ", CONSTANT.size(), " ", CONSTANT.is_empty())
	var read_only := [7, 8]
	read_only.make_read_only()
	var size_as_float: float = read_only.size()
	var empty_untyped = read_only.is_empty()
	print(size_as_float, " ", empty_untyped)
	var total := 0
	for i in typed.size():
		total += typed.size() - plain.size()
	print("total ", total)
