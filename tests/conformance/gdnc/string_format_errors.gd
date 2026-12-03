# `%` formatting errors. With both operands typed the interpreter uses the
# validated evaluator (OPERATOR_VALIDATED): an engine error, the format
# string as the result, and the script goes on. Untyped, a debug build
# evaluates `%` afresh each time (a script error); a release build keeps
# the validated evaluator of a place's first operand types, so with those
# a format error is the engine error and the format string, and with others
# the evaluation's result (the error's text).
func formatted(format, values):
	return format % values


func test():
	var format: String = "%d %d"
	var word: String = "x"
	print("typed: ", format % word)
	var values: Array = [1]
	print("typed array: ", format % values)
	var name: StringName = &"%s %s"
	print("typed name: ", name % values)
	format = format % word
	print("into itself: ", format)
	print("untyped: ", formatted("%d", "x"))
	print("untyped again: ", formatted("%d", "y"))
	print("untyped, other types: ", formatted("%d", [1, 2]))
	print("untyped, fine: ", formatted("%d", "z".length()))
	print("end")
