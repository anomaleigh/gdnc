# A script value read and written by name through the engine (Object.get(),
# Object.set(), get_property_list()), as GDScript::_get(), _set() and
# _get_property_list() answer: "script/source", then per class of the chain
# its constants, static variables and static functions (as Callables of the
# class declaring them). Source text set (source_code) is kept. (Setting
# "script/source" also reloads the script, which compiles the new text
# interpreted: requirements.md, §2.3.)
class Base:
	static func twice(x):
		return x * 2


class Derived extends Base:
	const K = 3
	static var count := 4

	static func thrice(x):
		return x * 3

	func plain():
		return 0


func test():
	var script = [Derived][0]
	print(script.get("K"), " ", script.get("count"))
	var own = script.get("thrice")
	var inherited = script.get("twice")
	print(typeof(own), " ", own.call(5), " ", own.get_method(), " ", own.get_object() == Derived)
	print(typeof(inherited), " ", inherited.call(5), " ", inherited.get_method(), " ", inherited.get_object() == Base)
	print(script.get("plain"))
	print(script.get("script/source") == "", " ", script.source_code == "")
	for property in script.get_property_list():
		if property.name in ["script/source", "count"]:
			print(property)
	script.source_code = "changed"
	print(script.get("script/source"), " ", script.source_code, " ", script.has_source_code(), " ", Derived.new().plain())
