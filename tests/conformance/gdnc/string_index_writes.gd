# `text[i] = value` on a String, typed and untyped: positive and negative
# indexes, a value of several characters (its first is written), an empty
# value (removes the character), characters beyond ASCII, a copy sharing
# the characters (left as it was), the String written into itself, writes
# in a loop; then the errors: an index out of range and, untyped, a value
# that is not a String.


func test():
	var typed := "hello"
	typed[0] = "J"
	typed[-1] = "y!"
	print(typed)
	var copy := typed
	typed[1] = "€"
	print(typed, " ", copy)
	typed[2] = ""
	print(typed, " ", typed.length())
	var untyped = "wörld"
	var value = "😀"
	untyped[1] = value
	untyped[-2] = "L"
	print(untyped, " ", untyped.length())
	var same := "ab"
	same[1] = same
	print(same)
	var line := "....."
	for i in line.length():
		line[i] = str(i)
	print(line)
	out_of_range("abc")
	print("after")
	not_a_string("abc")
	print("after")


func out_of_range(p_text: String) -> void:
	var text := p_text
	text[5] = "x"
	print("not reached ", text)


func not_a_string(p_text) -> void:
	var text = p_text
	text[0] = 5
	print("not reached ", text)
