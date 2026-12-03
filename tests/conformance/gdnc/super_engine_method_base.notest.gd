extends Node
# Used by super_engine_method.gd: `super.f()` to the engine class's methods.

var log_lines: Array[String] = []


func _init() -> void:
	log_lines.append("init")


func adopt(p_child: Node) -> int:
	super.add_child(p_child, true)
	super.set_meta("adopted", p_child.name)
	return super.get_child_count()
