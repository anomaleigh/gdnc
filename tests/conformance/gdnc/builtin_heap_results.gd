# Builtin methods whose result has heap storage (String, Array, Dictionary,
# packed arrays, StringName, NodePath...), which compiled code writes straight into
# a local or temporary target: fresh targets and reused ones, a target
# holding another type, the base or an argument as the target, typed
# results, a member as the target while a map() callback reads it, and an
# old value whose release prints (it goes when the interpreter's does).
# A packed array result after another packed array went through the same
# temporary: a Variant copy of a packed array shares it, so writing into
# the temporary in place would change the variable it was copied to.
class Talker:
	extends RefCounted

	func _to_string() -> String:
		print("_to_string runs")
		return "talker"


class Noisy:
	extends RefCounted
	var label := ""

	func _init(p_label: String):
		label = p_label

	func _notification(what):
		if what == NOTIFICATION_PREDELETE:
			print("freed ", label)


var held := [1, 2]


static func lines_of(text: String) -> PackedStringArray:
	var out := PackedStringArray()
	for field: String in text.trim_suffix("\n").split("\n"):
		out.append("<%s>" % field)
	return out


func test():
	var numbers := [3, 1, 2]
	var copy := numbers.duplicate()
	copy.append(4)
	var sorted_copy = numbers.duplicate()
	sorted_copy.sort()
	print(numbers, " ", copy, " ", sorted_copy)
	var scores := { "b": 2, "a": 1 }
	var keys := scores.keys()
	var values = scores.values()
	print(keys, " ", values, " ", scores.duplicate(), " ", scores.merged({ "c": 3 }))
	var bytes := "héllo".to_utf8_buffer()
	print(bytes, " ", "a,b".split(","), " ", PackedInt32Array([1, 2]).slice(1))
	print("node/path:x".get_slice("/", 0), " ", NodePath("a/b:c").get_concatenated_names(), " ", NodePath("a/b:c").get_concatenated_subnames())
	print(Array([1, 2]).map(func(x): return x * 2), " ", numbers.filter(func(x): return x > 1))

	var typed: Array[int] = [5, 6]
	var typed_copy := typed.duplicate()
	print(typed_copy, " ", typed_copy.get_typed_builtin(), " ", typed_copy.is_typed())

	var reused = 7
	for i in 3:
		reused = numbers.slice(i)
		print(reused)
	numbers = numbers.duplicate()
	numbers.append(9)
	print(numbers)
	var dictionary := { 1: 2 }
	var other = dictionary.merged({ 3: 4 })
	dictionary = dictionary.merged(dictionary)
	print(dictionary, " ", other)

	var noisy = [Noisy.new("old")]
	print("before")
	noisy = numbers.duplicate()
	print("after ", noisy)

	held = held.map(func(x):
		print("callback sees ", held)
		return x + 1)
	print(held)
	print(lines_of("a\nb\n"))
	var first := PackedInt32Array()
	var parts := "1,2".split(",")
	print(first, " ", parts)
	# String results: into a String, into a variable holding another type
	# (an object whose release prints, around a method that runs
	# _to_string()), the base or an argument as the target, a StringName
	# base, and the result kept while the target changes again.
	var text := "Hello"
	var shout := text.to_upper()
	var kept := shout
	shout = text.to_lower()
	var name_base: StringName = &"node_name"
	var trimmed := name_base.trim_suffix("_name")
	text = text.substr(1)
	var suffix := "lo"
	suffix = text.trim_suffix(suffix)
	print(shout, " ", kept, " ", trimmed, " ", text, " ", suffix)
	var holder = Noisy.new("string target")
	print("before format")
	holder = "{0}!".format([Talker.new()])
	print("after format ", holder)
	var number = 5
	number = text.repeat(2)
	print(number, " ", typeof(number))
