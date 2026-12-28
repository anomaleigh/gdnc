# A script's constants, static variables and functions named as members of
# Script: read through the script itself, the engine's come first, as they do
# for any object; the script's own code still reads its own.
const Named = preload("res://gdnc/script_member_names_named.notest.gd")


func test():
	Named.show()
	print(Named.resource_path, " ", Named.resource_name, "|", Named.resource_local_to_scene, " ", Named.plain, " ", Named.changed(), " ", Named.own)
	var script: Script = Named
	print(script.resource_path, " ", script.resource_name, "|", script.resource_local_to_scene)
	var value: Variant = Named
	print(value.resource_path, " ", value.resource_name, "|", value.resource_local_to_scene)
	for name in ["resource_path", "resource_name", "resource_local_to_scene", "changed", "reload", "get_path", "own", "plain", "helper"]:
		var got: Variant = value.get(name)
		print(name, " ", type_string(typeof(got)), " ", got if got is String or got is int or got is bool else "")
	value.set("resource_name", "set")
	print(value.resource_name, " ", script.resource_name)
	Named.show()
	value.set("reload", 5)
	value.set("plain", 6)
	Named.show()
	Named.resource_name = "set outside"
	Named.plain = 7
	print(Named.resource_name, " ", script.resource_name)
	Named.show()
	print(typeof(Named.changed) == TYPE_SIGNAL, " ", Named.helper.call())
	value.resource_name = ""
