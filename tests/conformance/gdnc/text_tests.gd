# begins_with() and ends_with() of Strings and StringNames, and a StringName's
# is_empty() and length(), which compiled code reads in the engine's memory
# (gdnc::text_has_edge(), gdnc::name_length()): empty, equal and longer texts,
# characters outside ASCII, constants, members, texts made at run time, a
# StringName argument, a target that is an operand, and a name that outlives its node.
const PATH := "res://maps/cave.tscn"
const NAME := &"cave_door"

var member := "member text"
var member_name := &"member name"


func edges(texts: Array[String]) -> void:
	for text in texts:
		var row := ""
		for edge in texts:
			row += "1" if text.begins_with(edge) else "0"
			row += "1" if text.ends_with(edge) else "0"
		var name := StringName(text)
		for edge in texts:
			row += "1" if name.begins_with(edge) else "0"
			row += "1" if name.ends_with(edge) else "0"
		print(row, " ", name.is_empty(), " ", name.length(), " ", text.is_empty(), " ", text.length())


func test():
	edges(["", "a", "b", "ab", "ba", "aba", "abab", "é", "aé", "éa", "中😀", "a中😀", "😀", "abc", "ABC", " "])
	print(PATH.begins_with("res://"), PATH.ends_with(".tscn"), PATH.ends_with(".res"), PATH.begins_with(PATH), PATH.ends_with(PATH + "x"))
	print(NAME.begins_with("cave"), NAME.ends_with("door"), NAME.is_empty(), NAME.length(), &"".is_empty(), &"".length())
	print("literal".begins_with("lit"), &"literal".ends_with("ral"), "".begins_with(""), "".ends_with("x"), &"".begins_with(""), &"".begins_with("x"))
	print(member.begins_with("member"), member.ends_with("name"), member_name.begins_with("member"), member_name.ends_with("name"), self.member_name.length())
	var made := "run" + str(member.length())
	var made_name := StringName(made)
	print(made.begins_with("run1"), made.ends_with("11"), made_name.begins_with("run1"), made_name.ends_with("11"), made_name.length())
	print(made.begins_with(&"run"), made_name.ends_with(&"11"), made.begins_with(made_name))
	var none: String
	var none_name: StringName
	print(none.begins_with(""), none.begins_with("a"), none.ends_with(""), none_name.is_empty(), none_name.length(), none_name.ends_with("a"))
	var result = made
	result = made.begins_with("run")
	print(result)
	var untyped = made_name
	print(untyped.begins_with("run"), untyped.is_empty(), untyped.length())
	var node := Node.new()
	node.name = "Enemy12"
	print(node.name.begins_with("Enemy"), node.name.ends_with("2"), node.name.is_empty(), node.name.length())
	var kept := node.name
	node.free()
	print(kept.begins_with("Enemy"), kept.length())
	var zero := "a" + char(0x10FFFF) + "b"
	print(zero.length(), zero.ends_with("b"), zero.begins_with("ab"))
	made.begins_with("run") # A result nothing takes.
