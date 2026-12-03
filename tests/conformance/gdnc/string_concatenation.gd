# Typed String + String, which compiled code writes straight into the
# target's String (gdnc::string_in()): a target that is also an operand
# (`s = s + "x"`), a target that held another type, chains, empty Strings,
# and a String shared with another variable (unchanged by the write).
func test():
	var s := "a"
	for i in 3:
		s = s + str(i)
	var shared := s
	s = s + s
	var held: Variant = 42
	var left := "x"
	var right := ""
	held = left + right
	var chain := left + "-" + s + "-" + right + "!"
	print(s, " ", shared, " ", held, " ", typeof(held), " ", chain, " ", right + right == "")
