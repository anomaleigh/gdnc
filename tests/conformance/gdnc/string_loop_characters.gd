# Each character of a String loop (ITERATE_STRING's substr(i, 1)), which
# compiled code makes in the loop's variable (gdnc::string_character()):
# written over the variable's own one-character String where nothing else
# holds it, else a new String. Characters kept (an Array, a lambda, the
# first `+=` onto an empty String, which shares the character), changed in
# the body, iterated by an inner loop, typed and untyped, held untyped
# (the generic loop) and not, and characters past the first plane.
func each(container) -> Array:
	var seen := []
	for x in container:
		seen.append(x)
	return seen


func count_e(container) -> int:
	var count := 0
	for x in container:
		if x == "e":
			count += 1
	return count


func test():
	var text := "héllo🙂中e"
	var joined := ""
	var flags := []
	for c in text:
		joined += c # The first shares the character's String.
		flags.append(c == "e")
	print(joined, " ", flags)
	var typed_joined := ""
	for c: String in text:
		typed_joined += c
	print(typed_joined, " ", count_e(text), " ", each(text))
	var kept := []
	var last := ""
	for c in text:
		kept.append(c)
		last = c
	print(kept, " ", last)
	var changed := []
	for c in "abc":
		c[0] = "z"
		changed.append(c)
		c += "!"
		changed.append(c)
	print(changed)
	var inner := []
	var d = null
	for c in "xy":
		for e in c:
			d = e
			inner.append(e)
	print(inner, " ", d)
	var lambdas := []
	for c in "pq":
		lambdas.append(func(): return c)
	print(lambdas.map(func(f): return f.call()))
	var single = "s"
	var from_single := []
	for c in single:
		from_single.append(c)
	print(from_single, " ", single)
