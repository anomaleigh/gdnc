# Script signals (Phase 3a): declared with and without typed arguments,
# emitted from inside and from another script, connected to compiled
# methods, visible to the engine (has_signal, get_signal_list,
# emit_signal, is_connected).
signal changed
signal moved(from: Vector2, to: Vector2)
signal named(node: Node, label)

var received := []


func on_changed():
	received.append("changed")


func on_moved(from: Vector2, to: Vector2):
	received.append("moved %s %s" % [from, to])


func on_pinged(count: int):
	received.append("pinged %d" % count)


func test():
	print(has_signal("changed"), " ", has_signal("moved"), " ", has_signal("missing"))
	for info in get_signal_list():
		if info.name in ["changed", "moved", "named"]:
			var args := []
			for arg in info.args:
				args.append("%s:%d:%s:%d" % [arg.name, arg.type, arg.class_name, arg.usage])
			print(info.name, " ", args)
	changed.connect(on_changed)
	moved.connect(on_moved)
	print(changed.is_connected(on_changed), " ", is_connected("moved", on_moved))
	changed.emit()
	moved.emit(Vector2(1, 2), Vector2(3, 4))
	emit_signal("changed")
	print(received)
	var helper := SignalHelper.new()
	helper.pinged.connect(on_pinged)
	helper.ping()
	helper.ping()
	helper.emit_signal("pinged", 10)
	print(received)
	print(changed, " ", changed.get_name(), " ", changed.get_object() == self)
	changed.disconnect(on_changed)
	changed.emit()
	print(received.size())
