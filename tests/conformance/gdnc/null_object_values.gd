# Steps that fail, whose results have a built-in type, and a method of each
# result called at once: a release build goes on after the error, with a value
# of that type. Godot's own takes null or a message for one, and crashes.
extends Node


class Held:
	extends RefCounted
	var dictionary: Dictionary = { "a": 1 }
	var typed_dictionary: Dictionary[String, int] = { "a": 1 }
	var array: Array = [1]
	var typed_array: Array[int] = [1]
	var packed_ints: PackedInt32Array = [1]
	var packed_bytes: PackedByteArray = [1]
	var packed_texts: PackedStringArray = ["a"]
	var packed_vectors: PackedVector2Array = [Vector2.ONE]
	var text: String = "a"
	var name: StringName = &"a"
	var path: NodePath = ^"a"
	var callable: Callable = str
	var pinged: Signal
	var vector: Vector2 = Vector2.ONE
	var color: Color = Color.RED
	var transform: Transform2D = Transform2D.IDENTITY
	var basis: Basis = Basis.IDENTITY
	var projection: Projection = Projection.IDENTITY
	var box: AABB = AABB()
	var number: int = 1
	var other: Held

	func get_dictionary() -> Dictionary: return dictionary
	func get_typed(of: int) -> Dictionary[String, int]: return { "a": of }
	func get_list() -> Array: return array
	func get_ints() -> PackedInt32Array: return packed_ints
	func get_text() -> String: return text


func test():
	var held: Held = null
	print("start")
	in_dictionary(held)
	in_typed_dictionary(held)
	in_array(held)
	in_typed_array(held)
	in_ints(held)
	in_bytes(held)
	in_texts(held)
	in_vectors(held)
	in_text(held)
	in_name(held)
	in_path(held)
	in_callable(held)
	in_signal(held)
	in_vector(held)
	in_color(held)
	in_transform(held)
	in_basis(held)
	in_projection(held)
	in_box(held)
	in_other(held)
	from_calls(held, Held.new())
	from_reads([{ "a": 1 }], [[1]], ["a"], { "a": [1] }, { "a": PackedInt32Array([1]) }, 9, "z")
	from_constructors(self, 1)
	print(from_stopped(Held.new()).size(), stopped_text(null).length())
	print("end")


func in_dictionary(held: Held) -> void:
	held.dictionary.has("a")
	held.dictionary.size()
	held.dictionary["b"] = 2
	held.dictionary.get("a")
	for key in held.dictionary: print("never")


func in_typed_dictionary(held: Held) -> void:
	held.typed_dictionary.has("a")
	held.typed_dictionary["b"] = 2
	for key in held.typed_dictionary: print("never")


func in_array(held: Held) -> void:
	held.array.has(1)
	held.array.append(1)
	held.array.size()
	for item in held.array: print("never")


func in_typed_array(held: Held) -> void:
	held.typed_array.has(1)
	held.typed_array.append(1)
	held.typed_array.size()
	for item in held.typed_array: print("never")


func in_ints(held: Held) -> void:
	held.packed_ints.has(1)
	held.packed_ints.append(1)
	held.packed_ints.size()
	for item in held.packed_ints: print("never")


func in_bytes(held: Held) -> void:
	held.packed_bytes.has(1)
	held.packed_bytes.append(1)
	held.packed_bytes.size()


func in_texts(held: Held) -> void:
	held.packed_texts.has("a")
	held.packed_texts.append("b")
	for item in held.packed_texts: print("never")


func in_vectors(held: Held) -> void:
	held.packed_vectors.has(Vector2.ONE)
	held.packed_vectors.append(Vector2.ONE)
	held.packed_vectors.size()


func in_text(held: Held) -> void:
	held.text.length()
	held.text.to_upper()
	(held.text + "b").length()


func in_name(held: Held) -> void:
	held.name.length()
	held.name.is_empty()


func in_path(held: Held) -> void:
	held.path.is_empty()
	held.path.get_name_count()


func in_callable(held: Held) -> void:
	held.callable.is_valid()
	held.callable.get_method()


func in_signal(held: Held) -> void:
	held.pinged.is_null()
	held.pinged.get_name()


func in_vector(held: Held) -> void:
	held.vector.length()
	(held.vector * 2.0).length()


func in_color(held: Held) -> void:
	held.color.to_html()


func in_transform(held: Held) -> void:
	held.transform.affine_inverse()
	(held.transform * Vector2.ONE).length()


func in_basis(held: Held) -> void:
	held.basis.transposed()


func in_projection(held: Held) -> void:
	held.projection.determinant()


func in_box(held: Held) -> void:
	held.box.get_volume()


func in_other(held: Held) -> void:
	held.other.other.dictionary.has("a")
	held.other.array.append(1)


func from_calls(held: Held, there: Held, wrong = "text") -> void:
	held.get_dictionary().has("a")
	held.get_typed(1).has("a")
	held.get_list().append(1)
	held.get_ints().append(1)
	held.get_text().length()
	there.get_typed(wrong).has("a")
	there.get_typed(wrong).size()
	var kept: Dictionary = held.get_dictionary()
	kept["a"] = 1
	var list: Array = held.get_list()
	list.append(1)
	var ints: PackedInt32Array = held.get_ints()
	ints.append(1)


func from_reads(dictionaries: Array[Dictionary], arrays: Array[Array], texts: Array[String], lists: Dictionary[String, Array], packed: Dictionary[String, PackedInt32Array], at: int, key) -> void:
	dictionaries[at].has("a")
	arrays[at].append(1)
	texts[at].length()
	lists["z"].append(1)
	lists[key].append(1)
	packed["z"].append(1)
	packed[key].size()
	var kept := dictionaries[at]
	kept["a"] = 1
	for item in arrays[at]: print("never")


func from_constructors(object, number) -> void:
	Dictionary(object).has("a")
	Array(number).append(1)
	PackedInt32Array(object).append(1)
	Basis(object).transposed()
	Transform2D(object).affine_inverse()


func from_stopped(held) -> Dictionary:
	var list: Array[int] = [1]
	list = held.array
	return { "a": list }


func stopped_text(value) -> String:
	var node: Node = value
	return node.name
