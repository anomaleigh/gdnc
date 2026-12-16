# A freed object written to an engine property holding an object
# (object_properties.gd): the lookup reports it. On its own, as the engine
# reads the freed object's class to find out: what the memory holds by then
# decides between this error and the setter's, interpreted too. On the web
# that varies from run to run (tools/conformance.py, WEB_SET_ASIDE).
extends Node


func test():
	var parent := Node.new()
	var child := Node.new()
	parent.add_child(child)
	child.owner = parent
	var gone := Node.new()
	gone.free()
	set_freed(child, gone)
	print(child.owner == parent)
	parent.free()


# Untyped, so the error is the property's, not the call's.
func set_freed(p_node: Node, p_owner):
	p_node.owner = p_owner # Runtime error: freed instance.
	print("not reached")
