# char(), ord(), Color8(), convert() and range() over their edge cases,
# typed and untyped (call_gdscript_utility(): error messages are made only
# for a call that fails, ord() reads a String's character in place and
# converts a StringName, range() writes its elements natively). Each failing call is in a function of its own: a runtime
# error ends the function making the call. (ord() of a String not one
# character long is the release failure-value gap, tested on its own.)
func test():
	var codes: Array = [65, 0xE9, 0xFFFF, 0x1F600, 0x10FFFF, 65.9, true]
	for code in codes:
		print(char(code).to_utf32_buffer())
	var typed_code := 0x1F600
	print(char(typed_code) == "😀")
	var texts: Array = ["A", "é", "😀", &"B"]
	for text in texts:
		print(ord(text))
	var typed_text := "z"
	print(ord(typed_text))
	var red := 255
	var half: Variant = 128
	print(Color8(red, half, 0), " ", Color8(red, half, 0, 64), " ", Color8(300, -1, half, half), " ", Color8(10.7, 0, 0))
	bad_char(0)
	bad_char(-5)
	bad_char(0xD800)
	bad_char(0xDFFF)
	bad_char(0x110000)
	var count = 4
	var built = range(count)
	built.append(9)
	built[0] = "zero"
	print(built, " ", range(count), " ", range(2, 9, 3), " ", range(5, 0, -2), " ", type_string(typeof(range(2, 3)[0])))
	var held := range(3)
	var shared = held
	shared[1] = 7
	print(held, " ", range(1, 1), " ", range(-count))
	converts()
	print("end")


func bad_char(code):
	print(char(code)) # Runtime error: not a valid character code.


# In an exported game the interpreter reports convert() as nonexistent (see
# utility_functions_more.gd), a runtime error that ends only this function.
func converts() -> void:
	var values: Array = [Vector2(1.5, -2.5), "3.5", 7, [1, 2], PackedByteArray([1, 2]), null]
	var types: Array = [TYPE_VECTOR2I, TYPE_FLOAT, TYPE_STRING, TYPE_PACKED_INT32_ARRAY, TYPE_ARRAY, TYPE_INT]
	for i in values.size():
		var result = convert(values[i], types[i])
		print(type_string(typeof(result)), " ", result)
	var same := Vector3(1, 2, 3)
	print(convert(same, TYPE_VECTOR3), " ", convert(same, TYPE_VECTOR3I))
