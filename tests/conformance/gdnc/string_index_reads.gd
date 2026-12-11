# Characters of a String read by index, served by the engine's indexed
# getter (gdnc::get_indexed_engine()) into targets holding a String, an
# object (its reference count shows the release), an Array or nil;
# negative indices; and a variable that is both the base and the target.
class Counted:
	extends RefCounted


func test():
	var text := "héllo😀"
	var typed: String = "start"
	var seen: Array = []
	for i in text.length():
		typed = text[i]
		seen.append(typed)
	for i in range(-1, -4, -1):
		seen.append(text[i])
	print(seen, " ", typed)
	var untyped = text
	var counted := Counted.new()
	var any = counted
	any = untyped[1]
	print(any, " ", typeof(any), " ", counted.get_reference_count())
	any = [1, 2]
	any = untyped[-1]
	print(any)
	any = null
	any = text[0]
	print(any)
	var self_base = "xyz"
	self_base = self_base[2]
	print(self_base)
