# The functions of Object, RefCounted, Script and Callable that no other test
# calls (conformance.py --self-test lists such ones), on objects of scripts.
# Helper: script_questions_other.notest.gd.
class Thing:
	signal hit(n)
	var at := Vector2(1, 2)
	var list = {"k": 1}
	func take(a = 0, b = 0, c = 0): return [a, b, c]


func test():
	var thing := Thing.new()
	thing.set_indexed("at:x", 5)
	thing.set_indexed("at", Vector2(thing.at.x, 7.5))
	print(thing.get_indexed("at:y"), thing.at, thing.get_indexed("nothing:x"))

	thing.add_user_signal("mine", [{"name": "n", "type": TYPE_INT}])
	print(thing.has_user_signal("mine"), thing.has_user_signal("hit"))
	thing.remove_user_signal("mine")
	print(thing.has_signal("mine"), thing.has_signal("hit"))

	var heard := []
	thing.hit.connect(func(n): heard.append(n))
	thing.set_block_signals(true)
	thing.hit.emit(1)
	print(thing.is_blocking_signals())
	thing.set_block_signals(false)
	thing.hit.emit(2)
	print(heard, thing.is_blocking_signals())

	thing.set_message_translation(false)
	print(thing.can_translate_messages(), thing.tr_n("one", "many", 1), thing.tr_n("one", "many", 3))
	thing.set_translation_domain(&"own")
	print(thing.get_translation_domain())

	print(thing.get_reference_count(), thing.reference(), thing.get_reference_count(), thing.unreference(), thing.get_reference_count())
	var counted := RefCounted.new()
	print(counted.init_ref(), counted.unreference()) # init_ref() takes one more.

	var node := ScriptQuestions.new()
	node.queue_free()
	print(node.is_queued_for_deletion())
	node.cancel_free()
	print(node.is_queued_for_deletion())

	var lambda := func(a, b = 1): return [a, b]
	for c: Callable in [thing.take, Callable(thing, "take"), lambda, thing.take.bind(1), thing.take.unbind(2), Callable()]:
		print(c.is_custom(), c.is_standard(), c.get_unbound_arguments_count(), c.get_bound_arguments_count(), c.is_valid())
	# (Not is_custom() of a static function: it has to be a custom one here;
	# see "Differences from GDScript" in docs/debugging.md.)
	var make := ScriptQuestions.make
	print(make.get_unbound_arguments_count(), make.get_bound_arguments_count(), make.is_valid(), make.bindv([6]).call())
	print(thing.take.bindv([8, 9]).call(7), lambda.bindv([3]).call(2), thing.take.bindv([]).call())

	var script := GDScript.new()
	script.set_source_code("extends Node")
	print(script.get_source_code(), script.has_source_code())

	Callable(node, "sync").rpc_id(1, 3)
	node.sync.rpc_id(1, 3)
	node.free()
