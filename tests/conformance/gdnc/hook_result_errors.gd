# A script's `_get_property_list()` and `_to_string()` returning the wrong
# thing: the interpreter's engine errors (GDScriptInstance::get_property_list()
# and to_string()), each with its code (the macro's "Condition ... is
# true." or "Method/function failed. ...") and its message. A desktop log
# prints only the message, so the runner's logger compares both.

class NotAnArray:
	func _get_property_list():
		return 5


class BadEntries:
	func _get_property_list():
		return [
			{"type": TYPE_INT},
			{"name": "no_type"},
			{"name": "", "type": TYPE_INT, "usage": PROPERTY_USAGE_STORAGE},
			{"name": "bad_type", "type": 999},
			{"name": "fine", "type": TYPE_INT, "usage": PROPERTY_USAGE_SCRIPT_VARIABLE},
		]


class NotAString:
	func _to_string():
		return 5


func listed(o: Object) -> Array:
	var names := []
	for p: Dictionary in o.get_property_list():
		if p["usage"] & PROPERTY_USAGE_SCRIPT_VARIABLE:
			names.append(p["name"])
	return names


func test():
	print(listed(NotAnArray.new()))
	print(listed(BadEntries.new()))
	print(str(NotAString.new()).begins_with("<RefCounted#"))
