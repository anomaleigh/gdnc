# _validate_property() rewrites properties as GDScriptInstance applies it:
# the script's variables, what _get_property_list() adds, and the engine
# class's own properties (Object::validate_property() asks the script last),
# through the property's Dictionary form; a key the hook removes takes
# PropertyInfo's default. The first level with its own hook answers, so a
# base's hook serves a derived class without one.
class Base extends Node:
	@export var stored := 2
	var plain := 1

	func _get_property_list():
		return [{ "name": "listed", "type": TYPE_INT, "usage": PROPERTY_USAGE_STORAGE }]

	func _validate_property(property: Dictionary):
		if property.name == "stored":
			property.usage = PROPERTY_USAGE_NO_EDITOR
		elif property.name == "plain":
			property.erase("usage")
			property.hint_string = typeof(property.name) == TYPE_STRING
		elif property.name == "listed":
			property.hint = PROPERTY_HINT_RANGE
			property.hint_string = "0,10"
		elif property.name == "editor_description":
			property.usage = 0


class Derived extends Base:
	var extra := 5


func show(object: Object):
	for property in object.get_property_list():
		if property.name in ["stored", "plain", "listed", "extra", "editor_description"]:
			print(property.name, " ", property.type, " ", property.hint, " ", property.hint_string, " ", property.usage)


func test():
	var base := Base.new()
	show(base)
	base.free()
	var derived := Derived.new()
	show(derived)
	derived.free()
