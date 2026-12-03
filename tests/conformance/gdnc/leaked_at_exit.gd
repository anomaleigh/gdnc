# An object the game never frees keeps its script alive until exit. There
# the interpreter detaches it (GDScriptLanguage::finish()), releasing the
# script and the resources it holds as constants; compiled scripts are
# released the same way (gdnc::detach_instances()), so the engine reports
# the same leaks at exit (tools/conformance.py compares them).
class Holder:
	const ICON := preload("res://gdnc/leaked_at_exit.notest.tres")
	var label := "held"


static var kept: Object


func test() -> void:
	var leaked := Holder.new()
	print(leaked.label, " ", Holder.ICON != null)
	var node := Node.new()
	node.set_meta("holder", Holder.new())
	print(node.get_meta("holder").label)
