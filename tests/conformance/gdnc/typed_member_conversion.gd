# Typed members of a script-typed value set from outside with a value of
# another builtin type: the set converts it as the interpreter's set by
# name does (GDScriptInstance::set()): an Array into a packed array, a
# StringName into a String, a String into a StringName or a NodePath.
class Holder:
	var numbers: PackedInt32Array
	var words: PackedStringArray
	var text: String
	var key: StringName
	var path: NodePath


func test():
	var holder := Holder.new()
	var values: Array = [1, 2]
	holder.numbers = values
	holder.words = ["a", "b"]
	holder.text = &"n"
	holder.key = "m"
	holder.path = "a/b"
	print(type_string(typeof(holder.numbers)), " ", holder.numbers)
	print(type_string(typeof(holder.words)), " ", holder.words)
	print(type_string(typeof(holder.text)), " ", type_string(typeof(holder.key)), " ", type_string(typeof(holder.path)))
	var name: StringName = &"q"
	holder.text = name
	var plain := "p"
	holder.key = plain
	print(type_string(typeof(holder.text)), " ", type_string(typeof(holder.key)))
