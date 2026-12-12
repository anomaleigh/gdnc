# A method of a value type whose result has heap storage (Color.to_html(),
# a String): on a typed local, a member and a constant, with its default
# argument left out (a call by name, interpreted) and given (typed and
# untyped), into typed and untyped variables, an Array's element and an
# expression, in a loop (the target holding the last pass's String).
const TINT := Color(0.25, 0.5, 0.75, 0.5)

var member := Color.CORNFLOWER_BLUE


func test():
	var color := Color(1.0, 0.0, 0.5, 0.25)
	var typed: String = color.to_html()
	var untyped = color.to_html(false)
	var flag = true
	var by_untyped_flag = color.to_html(flag)
	var values: Array = [member.to_html(), TINT.to_html(), TINT.to_html(false)]
	print(typed, " ", untyped, " ", by_untyped_flag, " ", values)
	print("#" + member.to_html(false) + "/" + str(color.to_html().length()))
	var last := ""
	for i in 3:
		color.r8 = i * 100
		last = color.to_html()
		values.append(last)
	print(last, " ", values)
