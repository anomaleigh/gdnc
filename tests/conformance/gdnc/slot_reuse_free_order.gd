# When an object GDScript left in a finished loop's stack slots is freed: as
# another variable is written there, so not by a loop that makes no pass or a
# branch not taken (found by fuzz.py --lifetimes).
class Told:
	var name := ""

	func _init(p_name: String) -> void:
		name = p_name

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed ", name)


class Lister:
	extends Told
	var size := 2
	var at := 0

	func _iter_init(_arg) -> bool:
		at = 0
		return at < size

	func _iter_next(_arg) -> bool:
		at += 1
		return at < size

	func _iter_get(_arg) -> Variant:
		return Told.new("listed %d" % at)


# Leaves the last element, its list and a counter behind.
func in_order(n: int) -> void:
	if n >= 0:
		var lister := Lister.new("lister")
		for x in lister:
			print(x.name)
	print("range next")
	for i in range(n, n + 2):
		print(i)
	print("end of in_order")


# Only a Dictionary's loop leaves its counter's slot alone when empty.
func dictionaries(entries: Dictionary) -> void:
	if entries != null:
		for x in [Told.new("a"), Told.new("b")]:
			print(x.name)
	if entries != null:
		var filler := 1
		print(filler)
		for key in entries:
			print(key)
	print("end of dictionaries")


# The loop's variable is written at its first pass.
func numbers(n: int, floats: PackedFloat64Array, text: String) -> void:
	if n >= 0:
		for x in [Told.new("c")]:
			print(x.name)
	if n >= 0:
		for i in n:
			print(i)
	print("after int")
	if n >= 0:
		for i in range(n):
			print(i)
	print("after range")
	if n >= 0:
		for f in floats:
			print(f)
	print("after floats")
	if n >= 0:
		for c in text:
			print(c)
	print("end of numbers")


# Loops that run no script code, whose variables may never be written.
func quiet(n: int, taken: bool) -> int:
	var total := 0
	if n >= 0:
		for x in [Told.new("d")]:
			print(x.name)
	if n >= 0:
		for i in n:
			if taken:
				var twice := i * 2
				total += twice
	print("after quiet")
	for i in n:
		if not taken:
			continue
		var thrice := i * 3
		var more := thrice + 1
		total += thrice + more
	print("end of quiet ", total)
	return total


func quiet_while(n: int) -> int:
	var total := 0
	if n >= 0:
		for x in [Told.new("e")]:
			print(x.name)
	if n >= 0:
		while total < n:
			var next := total + 1
			total = next
	print("end of quiet_while ", total)
	return total


# The list is let go of only where the loop is not left early.
func left_early(n: int) -> void:
	for i in 3:
		if i == 1:
			for x in [Told.new("f%d" % i)]:
				print(x.name)
		if i == n:
			continue
		if i >= 0:
			var number := i * 2
			var other := number + 1
			var last := other * 0.5
			print(number, other, last)
	print("end of left_early")


func test():
	print("--- in_order")
	in_order(1)
	print("--- dictionaries")
	dictionaries({})
	dictionaries({"k": 1})
	print("--- numbers")
	numbers(0, PackedFloat64Array(), "")
	numbers(1, PackedFloat64Array([0.5]), "t")
	print("--- quiet")
	quiet(0, true)
	quiet(2, false)
	quiet(2, true)
	print("--- quiet_while")
	quiet_while(0)
	quiet_while(2)
	print("--- left_early")
	left_early(1)
	left_early(2)
	print("--- end")
