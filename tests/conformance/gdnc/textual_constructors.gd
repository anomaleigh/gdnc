# String, StringName and NodePath built from one another (the engine's own
# constructor for the argument's type, which compiled code calls directly
# when that type is known): constants, typed variables, a node's name, an
# empty value, and an untyped value (the lookup by argument type). A typed
# StringName's text is copied natively (gdnc::assign_name_text()): into
# untyped and typed variables and a member, names made at run time and
# gone before their Strings, beyond ASCII, empty, over the same text.
func test():
	var text := "Path/To:prop"
	var name := &"Spawned7"
	var path := NodePath("Child/Grand:position")
	var empty := ""
	print(String(name), " ", StringName(text), " ", NodePath(text), " ", String(path), " ", String(text))
	print(typeof(String(name)), " ", typeof(StringName(text)), " ", typeof(NodePath(text)), " ", typeof(StringName(name)))
	print(String(name).length(), " ", StringName(text) == &"Path/To:prop", " ", NodePath(text).get_subname_count(), " [", String(StringName(empty)), "]")
	var node := Node.new()
	node.name = &"Hero"
	var total := 0
	for i in 3:
		total += String(node.name).length()
	print(total, " ", String(node.get_path()) == String(NodePath("Hero")))
	node.free()
	var loose = &"loose"
	print(String(loose), " ", typeof(String(loose)))
	names_to_strings()


var member_text: String


func names_to_strings():
	var kept: String
	var loose_kept
	for i in 3:
		var made := StringName("gdnc_made_%d_" % i + "é🙂")
		kept = String(made)
		loose_kept = String(made)
		kept = String(made) # Over the same text.
	print(kept, " ", loose_kept, " ", typeof(loose_kept), " ", kept.length())
	var nothing := StringName()
	var empty_name := &""
	member_text = String(nothing)
	print("[", member_text, "][", String(empty_name), "] ", String(nothing).is_empty(), " ", member_text.length())
	var unicode: StringName = &"名前🙂"
	member_text = String(unicode)
	var joined := ""
	for i in 1000:
		joined = String(unicode)
	print(member_text, " ", joined == member_text, " ", String(unicode).unicode_at(2))
