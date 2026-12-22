# A local whose only value is an empty container or a text, assigned in a
# block that may not run: a loop after the block finds null, an error,
# where the value would otherwise prove what the loop goes over.
func array(run: bool) -> void:
	var items
	if run:
		items = []
		items.append(1)
	for item in items:
		print("array ", item)
	print("array end")


func packed(run: bool) -> void:
	var items
	if run:
		items = PackedInt32Array()
		items.append(2)
	for item in items:
		print("packed ", item)
	print("packed end")


func string(run: bool) -> void:
	var text
	if run:
		text = "ab"
	for letter in text:
		print("string ", letter)
	print("string end")


func other_branch(run: bool) -> void:
	var items
	if run:
		print("nothing assigned")
	else:
		items = []
		items.append(3)
	for item in items:
		print("branch ", item)
	print("branch end")


func in_loop(passes: int) -> void:
	var items
	for i in passes:
		items = []
		items.append(i)
	for item in items:
		print("loop ", item)
	print("loop end")


# Assigned in the loop's own block or one around it: always set.
func always(run: bool) -> void:
	if run:
		var items
		items = []
		items.append(4)
		if items:
			for item in items:
				print("always ", item)


func test():
	array(true)
	packed(true)
	string(true)
	other_branch(false)
	in_loop(2)
	always(true)
	array(false)
	packed(false)
	string(false)
	other_branch(true)
	in_loop(0)
