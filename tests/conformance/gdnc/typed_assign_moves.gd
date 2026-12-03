# A value assigned to a typed variable from a temporary the next op clears
# moves into it rather than being copied (gdnc::convert_discarded()): the
# variable holds the same value, objects are freed when the interpreter
# frees them, and a value of another type is still converted.
class Tracked:
	var name := ""

	func _init(p_name: String) -> void:
		name = p_name

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed ", name)


func make(name: String) -> Array:
	return [Tracked.new(name)]


func table() -> Dictionary:
	return {"t": Tracked.new("in table")}


func test() -> void:
	var held: Array = make("first")
	print("held ", held[0].name)
	held = make("second")
	print("replaced")
	var row: Dictionary = table()
	print(row["t"].name)
	row = {}
	print("cleared")
	var numbers: Array = PackedInt32Array([1, 2])
	var words: PackedStringArray = ["a", "b"]
	print(numbers, " ", typeof(numbers), " ", words, " ", typeof(words))
	var lists := {1: [Tracked.new("listed")]}
	var got: Array = lists.get(1, [])
	lists.clear()
	print("got ", got[0].name)
	got = []
	print("end")
