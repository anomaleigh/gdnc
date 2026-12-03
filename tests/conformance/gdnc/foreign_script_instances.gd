# Compiled code finds an object's compiled script instance natively
# (instance_data() in bridge/src/gdnc_instance.cpp); objects with another
# language's script instance, or none, must not be taken for one.
class Inner:
	var v := 1


func value_of(item: Inner) -> int:
	return item.v


func test() -> void:
	var script := GDScript.new()
	script.source_code = "extends RefCounted\nvar v := 2\n"
	script.reload()
	var foreign = script.new()
	print("foreign is Inner: ", foreign is Inner)
	print("foreign v: ", foreign.v)
	var plain = RefCounted.new()
	print("plain is Inner: ", plain is Inner)
	var inner = Inner.new()
	print("inner is Inner: ", inner is Inner, ", v ", value_of(inner))
	var items: Array = [foreign, plain, inner]
	for item in items:
		print(item is Inner)
