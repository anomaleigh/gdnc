# Names an instance answers when read or written dynamically, in
# GDScriptInstance::get()'s order: member variables, constants, static
# variables, then methods as Callables. Also property hints and
# @export_group entries in the property list.
const SPEED = 3
const NAMES = ["a", "b"]
enum Mode { WALK, RUN }

static var shared := 7

@export_group("Movement")
@export_range(0, 10, 0.5) var speed := 1.0
@export_enum("Small", "Large") var size := 0
@export var target: Resource


func method(value):
	return "method %s" % value


func test():
	var me = self
	print(me.SPEED, " ", me.NAMES, " ", me.Mode, " ", me.get("Mode"))
	print(me.shared)
	me.shared = 9
	print(shared, " ", me.get("shared"))
	me.set("shared", "not an int") # Converted with int's constructor (to 0), as GDScript::_set() does.
	print(shared)
	print(me.method.call(1), " ", me.get("method").get_method())
	for property in get_property_list():
		if property.usage & (PROPERTY_USAGE_SCRIPT_VARIABLE | PROPERTY_USAGE_GROUP):
			print(property.name, " ", property.type, " ", property.hint, " ", property.hint_string, " ", property.class_name, " ", property.usage)
