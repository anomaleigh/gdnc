# A `match` expression pattern reads the type constants Godot adds for it
# (TYPE_STRING, 4, and TYPE_STRING_NAME, 21) after the pattern's own
# constant. Here one slot also holds a 4 computed on the device (`**`), so
# reads of the slot are out of the order they were added in; they all read
# the same 4 on every machine.
enum State { A, B, C, D, E }


func test():
	var power := 2 ** 2
	match power:
		State.E:
			print("E")
		_:
			print("other")
	match "x":
		State.E:
			print("E")
		"x":
			print("x")
