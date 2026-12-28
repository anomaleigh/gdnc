# A script printed, or made a String: with its name and path, as a GDScript.
# Code tells a script from other objects by that text ("<GDScript#").
extends Node

class Inner:
	extends RefCounted


func test():
	var script: Script = get_script()
	print(script)
	print(Inner, " ", Inner.new().get_script(), " ", [script], {1: Inner})
	print(str(script).contains("<GDScript#"), str(Inner).begins_with("():<GDScript#"))
	print("%s" % script == str(script), script.to_string() == str(script), str(script).ends_with("#%d>" % script.get_instance_id()))
	var untyped = Inner
	print(str(untyped) == str(Inner), " ", untyped)
	script.resource_name = "named"
	print(script)
	script.resource_name = ""
	print(load("res://gdnc/script_as_text.gd"))
