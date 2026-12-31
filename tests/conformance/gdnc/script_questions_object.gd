# What objects made from scripts answer of their methods, signals and
# properties. Helper: script_questions_other.notest.gd.
class Loud extends RefCounted:
	signal a
	signal b(x: int, y: Node)
	func rest(first, ...more: Array): return more
	func opt(p, q := 1, r = null): return p
func test():
	var kid := ScriptQuestions.Kid.new()
	var node := Node.new()
	var loud := Loud.new()
	for o: Object in [kid, loud]:
		var s: GDScript = o.get_script()
		print(s.instance_has(kid), s.instance_has(node), s.instance_has(loud), " ", o.get_class())
		for n in ["sync", "make", "ping", "rest", "opt", "nothing", "queue_free", "get_class"]:
			print(n, " ", o.has_method(n), " ", o.get_method_argument_count(n))
		for n in ["moved", "grew", "a", "b", "ready", "nothing"]:
			print(n, " ", o.has_signal(n), " ", o.has_user_signal(n), " ", o.get_signal_connection_list(n).size() if o.has_signal(n) else -1)
		for n in ["speed", "level", "size", "plain", "nothing"]:
			print(n, " ", o.property_can_revert(n), " ", o.property_get_revert(n), " ", n in o)
	print(kid.get_node_rpc_config(), kid.get_script().get_rpc_config())
	print((ScriptQuestions as GDScript).instance_has(kid), (ScriptQuestions.Kid as GDScript).instance_has(kid))
	kid.moved.connect(func(_f, _t): pass)
	print(kid.get_incoming_connections().size(), kid.moved.get_connections().size(), kid.moved.has_connections())
	kid.free()
	node.free()
