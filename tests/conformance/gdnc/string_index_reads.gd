# Characters of a String read by index (gdnc::string_get_char()) into
# targets holding a String, an object (its reference count shows the
# release, and its predelete prints), an Array or nil; negative
# indices, and ones out of bounds; a variable that is both the base and the
# target; and characters kept elsewhere, which the next read, written over
# the target's own String, must not change.
class Counted:
	extends RefCounted


class Watcher:
	extends RefCounted

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed")


class Holder:
	var held

	func read(text: String, index: int) -> void:
		held = text[index]


func out_of_bounds(text: String, index: int) -> void:
	var letter = "kept"
	print("before ", letter)
	letter = text[index]
	print("not reached in a debug build")


func kept_characters(text: String) -> void:
	var letters := []
	var by_letter := {}
	var letter := ""
	var last := ""
	for i in text.length():
		letter = text[i]
		letters.append(letter)
		by_letter[letter] = i
		last = letter
		letter = text[-1 - i]
	print(letters, " ", by_letter, " ", letter, " ", last)
	letter = text[0]
	letter[0] = "z"
	print(letter, " ", text)
	letter = text[1]
	letter += "!"
	print(letter, " ", text)
	var lambda := func(): return letter
	letter = text[2]
	print(lambda.call(), " ", letter)


func counts(text: String) -> Array:
	var vowels := 0
	var pairs := 0
	for i in text.length():
		if text[i] == "e" or text[i] in "aiou":
			vowels += 1
		if text[i] == text[-1 - i]:
			pairs += 1
	return [vowels, pairs]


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
	kept_characters("héllo😀中")
	print(counts("a level ulevel e"))
	var one := "q"
	one = one[0]
	one = one[-1]
	print(one)
	var holder := Holder.new()
	var watcher := Watcher.new()
	holder.held = watcher
	watcher = null
	holder.read("abc", 1)
	print(holder.held)
	var replaced := "\uFFFD\U10FFFF\u0001"
	print([replaced[0], replaced[1], replaced[2]].map(func(c): return c.unicode_at(0)))
	for index in [3, -4, 1 << 40, -(1 << 40)]:
		out_of_bounds("abc", index)
	out_of_bounds("", 0)
