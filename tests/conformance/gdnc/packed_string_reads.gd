# PackedStringArray elements read in the engine's memory
# (gdnc::packed_string_get()): typed and untyped reads, negative indices,
# each String a copy that later changes to the array leave alone, for loops
# into an untyped, a typed and a converting variable, an empty array, the
# loop's variable holding the last reference to a String it made, a
# later element written inside the loop (which sees it: the loop's copy
# shares the array, as the interpreter's), a coroutine, an element read
# into a variable already holding it (nothing to do, as CowData::_ref()'s
# self-assignment) or holding another, and an out-of-bounds read (the
# target kept in a release build).
signal step


func test():
	var names := PackedStringArray(["ä", "bee", "", "😀d"])
	var first: String = names[0]
	var last = names[-1]
	var untyped = names
	var middle = untyped[1]
	names[0] = "changed"
	print(first, " ", last, " ", middle, " ", names[-4], " ", typeof(last))
	var seen: Array = []
	for s in names:
		seen.append(s)
		names[3] = "late" # Seen by the loop: its copy shares the array.
	for s: String in PackedStringArray(["t"]):
		seen.append(s + "!")
	for s: StringName in PackedStringArray(["n"]):
		seen.append(typeof(s))
	for s in PackedStringArray():
		seen.append(s)
	for s in PackedStringArray(["m", "n"]):
		s = s + str(seen.size()) # The next element replaces this String's last reference.
		seen.append(s)
	print(seen, " ", names.size())
	# Strings made at run time, held by the array alone, each read many
	# times into the loop's variable: their counts must come back as they were.
	var made := PackedStringArray()
	for k in 3:
		made.append(str(k).repeat(20))
	var last_made := ""
	for k in 5:
		for s in made:
			last_made = s
	made = made.duplicate()
	print(made, " ", last_made)
	var words := PackedStringArray(["alpha", "", "gamma", "alpha"])
	var word: String
	for k in [0, 0, 1, 1, 2, 3, 0, -1, -4, 2]:
		word = words[k]
		seen.append(word)
	words[2] = "replaced"
	print(seen.slice(-10), " ", word, " ", words[2])
	word = words[2]
	var any = words[1]
	any = words[1]
	print(word, " '", any, "' ", typeof(any))
	print(await waiting_loop(PackedStringArray(["p", "q"])))
	print(out_of_bounds(names))


func waiting_loop(list: PackedStringArray) -> Array:
	var seen: Array = []
	for s in list:
		seen.append(s)
		step.emit.call_deferred()
		await step
	return seen


func out_of_bounds(list: PackedStringArray) -> String:
	var kept := "kept"
	var k := 100
	kept = list[k] # Runtime error.
	return kept
