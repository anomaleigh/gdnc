# `Signal(OBJECT, "name")` of a constant object is a constant, as Callable()
# is: the usual way to give a script a static signal. Its helper:
# constant_signals_helper.notest.gd.
extends Node

const Me = preload("res://gdnc/constant_signals.gd")
const OUTSIDE = preload("res://gdnc/constant_signals_helper.notest.gd")
const RAMP = preload("res://gdnc/constant_signals.notest.tres")
const LISTED = [Signal(RAMP, "changed"), Signal(Me, &"nothing"), Signal()]
const NAMED = { moved = Signal(Inner, "moved") }

static var grabbed: Signal = (func():
	if (Me as Object).has_user_signal("grabbed"):
		return (Me as Object).grabbed
	(Me as Object).add_user_signal("grabbed")
	return Signal(Me, "grabbed")
).call()
static var dropped := make("dropped")


class Inner:
	static func moved_signal() -> Signal:
		return Signal(Inner, "moved")


static func make(name: String) -> Signal:
	if not (Me as Object).has_user_signal(name):
		(Me as Object).add_user_signal(name)
	return Signal(Me, name)


static func hear(value: int) -> void:
	print("heard ", value)


func test():
	grabbed.connect(hear)
	grabbed.emit(1)
	Signal(Me, "grabbed").emit(2)
	print(grabbed == Signal(Me, "grabbed"), " ", grabbed.get_name(), " ", grabbed.get_object() == Me, " ", grabbed.is_connected(hear))
	dropped.connect(hear, CONNECT_ONE_SHOT)
	dropped.emit(3)
	dropped.emit(4)
	print(Signal(Me, "dropped").get_connections().size())

	(Inner as Object).add_user_signal("moved")
	NAMED.moved.connect(hear)
	Inner.moved_signal().emit(5)
	print(NAMED.moved == Inner.moved_signal(), " ", NAMED.moved.has_connections())

	LISTED[0].connect(func(): print("ramp changed"))
	RAMP.emit_changed()
	Signal(RAMP, "changed").emit()
	print(LISTED[1].get_name(), " ", LISTED[1].get_object() == Me, " ", LISTED[2].is_null(), " ", LISTED.size())

	(OUTSIDE as Object).add_user_signal("told")
	Signal(OUTSIDE, "told").connect(hear)
	OUTSIDE.tell(6)
	print(Signal(OUTSIDE, "told").get_object_id() == (OUTSIDE as Object).get_instance_id())
	print(Signal(Engine, "nothing").get_name(), " ", Signal(Engine, "nothing").get_object() == Engine)

	wait()
	grabbed.emit(7)


func wait() -> void:
	print("waited for ", await Signal(Me, "grabbed"))
