# `super.f()` where f is the engine class's method, not a script's
# (OPCODE_CALL_SELF_BASE calls the native method bind): from a script that
# extends Node directly and from one whose base script lacks f, with
# arguments and results. (`super._init()` with no _init in a base script
# is a parse error, so the compiler's `_init` case is never reached from here.)
const Base = preload("res://gdnc/super_engine_method_base.notest.gd")
const Child = preload("res://gdnc/super_engine_method_child.notest.gd")


func test():
	var base: Node = Base.new()
	print(base.adopt(Node.new()), " ", base.get_meta("adopted"), " ", base.log_lines)
	var child: Node = Child.new()
	print(child.adopt_named(Node.new(), "Named"), " ", child.get_child_count(), " ", child.log_lines)
	base.free()
	child.free()
