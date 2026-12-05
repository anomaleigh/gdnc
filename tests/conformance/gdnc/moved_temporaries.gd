# Typed String, StringName, NodePath and packed array locals assigned from
# temporaries, which compiled code moves where the temporary is written
# again before any read: in straight code, branches, loops with break and
# continue, and with values shared with other variables before and after.
func make_ints(n: int) -> PackedInt32Array:
	var result := PackedInt32Array()
	for i in n:
		result.append(i)
	return result


func test():
	var names: Array[String] = ["pawn", "rook", "mage", "giant"]
	var shared := PackedInt32Array([7, 8])
	var ints := shared
	ints = make_ints(3)
	ints.append(99)
	print(shared, " ", ints)
	var copy := ints
	ints = ints + PackedInt32Array([5])
	copy.append(6)
	print(ints, " ", copy)

	var text: String = "start"
	var name: StringName = &"none"
	var path: NodePath = ^"a/b"
	for i in 10:
		if i == 7:
			break
		text = names[i & 3] + str(i)
		if i % 3 == 0:
			name = StringName(text)
			continue
		elif i % 3 == 1:
			path = NodePath(text + "/child")
		else:
			text = text.to_upper()
		text += "!"
		print(text, " ", name, " ", path)
	print(text, " ", name, " ", path)

	var floats := PackedFloat64Array()
	var k := 0
	while k < 4:
		var step := PackedFloat64Array([k * 0.5])
		floats = floats + step
		var label: String = "k=%d" % k
		k += 1
		if k == 2:
			continue
		print(label, " ", floats, " ", step)

	var last := ""
	for word in names:
		var upper: String = word.to_upper()
		match word:
			"rook":
				upper = upper + upper
			"mage":
				last = upper
		print(upper, " ", last)
