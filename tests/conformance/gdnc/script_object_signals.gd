extends Node
# A script value is an object too: asked for signals it does not have, it
# answers as any resource, and it has no script of its own. The engine asks
# the script instance GDNC gives a script object, with no null check.

signal declared

class Inner:
	signal inner_declared

func ask(script: Object) -> void:
	print(script.has_signal(&"changed"), script.has_signal(&"declared"), script.has_signal(&"no_such"))
	var names := script.get_signal_list().map(func(found: Dictionary): return found.name)
	print("changed" in names, "declared" in names, "inner_declared" in names)
	print(script.is_connected(&"changed", test), script.get_script())
	print(script.connect(&"changed", test) == OK, script.is_connected(&"changed", test))
	script.disconnect(&"changed", test)
	print(script.get_signal_connection_list(&"changed").size())
	print(script.is_connected(&"no_such", test), script.has_connections(&"no_such"))
	print(script.connect(&"no_such", test))
	print(script.has_user_signal(&"added"))
	script.add_user_signal("added")
	print(script.has_signal(&"added"), script.has_user_signal(&"added"))

# Neither sees nor loses anything through get_script() and set_script().
func own_script(script: Script) -> void:
	var by_name = script
	print(script.get_script(), by_name.get_script(), script.get("script"), by_name.script)
	script.set_script(null)
	by_name.set_script(null)
	by_name.set("script", null)
	print(by_name.twice(2), script.new() != null, script.has_method("twice"))

static func twice(value: int) -> int:
	return value * 2

func test() -> void:
	ask(get_script())
	ask(Inner)
	own_script(get_script())
	var script: Script = get_script()
	print(script.get("no_such"), script.get_property_list().size() > 0)
	script.set("no_such", 1)
	print(script.get("no_such"))
