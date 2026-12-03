extends "res://gdnc/super_engine_method_base.notest.gd"
# Used by super_engine_method.gd: the base script lacks the method, so
# `super.f()` reaches the engine class's.


func adopt_named(p_child: Node, p_name: String) -> String:
	p_child.name = p_name
	super.add_child(p_child)
	return str(super.get_meta("adopted", "none"), " ", super.get_child_count(), " ", adopt(Node.new()))
