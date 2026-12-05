# Coroutine frames hold their Variant and String variables (locals,
# temporaries, parameters, a rest parameter) over gdnc::LocalVariant and
# LocalString: values kept across awaits, released when the frame goes
# (the object prints when freed, when the interpreter frees it), the await's
# result (one value, several, none), and the result `completed` carries.
extends Node

signal ping(value)
signal pair(a, b)
signal bare


class Noisy:
	extends RefCounted
	var label := ""

	func _init(p_label: String):
		label = p_label

	func _notification(what):
		if what == NOTIFICATION_PREDELETE:
			print("freed ", label)


func carry(p_text: String, p_value, ...p_rest: Array) -> String:
	var held = Noisy.new("held")
	var text := p_text + "!"
	var got = await ping
	print("got ", got, " ", text, " ", p_value, " ", p_rest, " ", held.label)
	var both = await pair
	print("both ", both)
	var none = await bare
	print("none ", none)
	held = null
	return text + str(got)


func plain() -> Dictionary:
	var value = await ping
	return { "done": value }


func test():
	var state = call("carry", "hi", [1, 2], "x", 3) # Not awaited: the state.
	state.completed.connect(func(result): print("result ", result))
	ping.emit("pong")
	pair.emit("a", 2)
	bare.emit()
	var later = call("plain")
	later.completed.connect(func(result): print("plain ", result))
	ping.emit("again")
	var dropped = call("carry", "gone", null)
	dropped = null
	print("end")
