# String engine properties read through their getters into untyped and
# String-typed Variant targets: one already holding a String (the read
# swaps in place), one holding something else, a discarded read, a
# script's own engine property (self), and a read in a coroutine.
class Labelled extends Node:
	signal step

	func own() -> String:
		var a = 5
		a = editor_description
		var b = "old"
		b = editor_description
		return "%s|%s" % [a, b]

	func later() -> String:
		var a = "x"
		await step
		a = editor_description
		return a


func test():
	var label := Label.new()
	label.text = "hello"
	var a = 1
	a = label.text
	var b = "previous"
	var keep = b
	b = label.text
	label.text = "changed"
	print(a, " ", b, " ", keep, " ", label.text)
	label.text
	var names = [label.text, label.text]
	print(names)
	label.free()

	var labelled := Labelled.new()
	labelled.editor_description = "described"
	print(labelled.own())
	var later := func(): print(await labelled.later())
	later.call()
	labelled.step.emit()
	labelled.free()
