# Arrays are read natively (gdnc::array_at() and get_indexed() in
# bridge/src/gdnc_runtime.h): indexing, including from the end, and `for`
# loops, which see the array change under them as the interpreter's do.
const FIXED: Array[int] = [4, 5, 6]


func test() -> void:
	var numbers: Array[int] = [10, 20, 30]
	print(numbers[0], " ", numbers[2], " ", numbers[-1], " ", numbers[-3])
	var mixed: Array = ["a", 2, Vector2i(3, 4), [5]]
	print(mixed[0], " ", mixed[-2], " ", mixed[3][0])
	print(FIXED[1], " ", FIXED[-1], " read-only ", FIXED.is_read_only())
	for value in FIXED:
		print("fixed ", value)

	var empty: Array[int] = []
	for value in empty:
		print("never ", value)
	print("empty size ", empty.size())

	var growing: Array[int] = [1, 2]
	for value in growing:
		if growing.size() < 5:
			growing.append(value * 10)
		print("growing ", value)

	var shrinking: Array[int] = [1, 2, 3, 4, 5]
	for value in shrinking:
		shrinking.erase(value)
		print("shrinking ", value, " left ", shrinking.size())

	var replaced: Array[int] = [7, 8, 9]
	for value in replaced:
		replaced = [0]
		print("replaced ", value)

	var grid: Array[Array] = [[1, 2], [3, 4]]
	var total := 0
	for row in grid:
		for cell in row:
			total += cell
	print("grid total ", total, " corner ", grid[-1][-1])
