# A typed result stored into an untyped variable (emit_assign()): its
# temporary swapped in and the variable's old value released at the
# assignment, where the interpreter's copy releases it. Results of types
# that hold no object (String, StringName, NodePath, packed arrays, math
# values) from operators, methods and constructors; the variable's old
# value an object freed right there; the temporary written again
# afterwards; a loop and a coroutine. Arrays, Dictionaries and Callables
# keep the copy (their temporary's reference can keep objects alive).
signal step

class Noisy:
	var name := ""
	func _init(p_name: String) -> void:
		name = p_name
	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed ", name)


func test():
	var text := "ab"
	var r = Noisy.new("first")
	r = text + "c" # "first" freed here.
	print("1 ", r)
	r = Noisy.new("second")
	r = text.to_upper() # "second" freed here.
	print("2 ", r)
	r = Noisy.new("third")
	r = PackedStringArray([text, "d"]) # "third" freed here.
	print("3 ", r)
	r = Noisy.new("fourth")
	r = StringName(text) # "fourth" freed here.
	print("4 ", r, " ", typeof(r))
	r = Noisy.new("fifth")
	r = Vector2(1, 2) * 2.0 # "fifth" freed here.
	print("5 ", r)
	var keep = Noisy.new("kept in an array")
	r = [keep]
	keep = null
	r = Noisy.new("sixth") # The array, and "kept in an array", freed here.
	print("6 ", r.name)
	r = null
	var line = ""
	for i in 4:
		line = line + str(i) # The temporary reused each time.
	print("7 ", line)
	var parts = null
	for i in 3:
		parts = (text + str(i)).split("b")
	print("8 ", parts)
	print("9 ", await waiting())


func waiting() -> String:
	var held = Noisy.new("held across an await")
	held = "x" + "y" # Freed here.
	step.emit.call_deferred()
	await step
	held = held + "z"
	return held
