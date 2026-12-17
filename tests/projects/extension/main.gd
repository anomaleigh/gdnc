extends Node


func _ready() -> void:
	var other := Other.new()
	for i in 2:
		var dictionary: Dictionary = other.get_dictionary()
		var array: Array = other.get_array()
		var path: NodePath = other.get_path()
		var text: String = other.get_text()
		var title: StringName = other.get_name()
		var callable: Callable = other.get_callable()
		var bytes: PackedByteArray = other.get_bytes()
		print(dictionary, " ", array, " ", path, " ", text, " ", title, " ", callable.call(), " ", bytes)
		print(other.state, " ", Other.make_dictionary())
		var untyped = other
		print(untyped.get_dictionary(), " ", untyped.state, " ", untyped.get_array())
		other.get_dictionary()
	get_tree().quit()
