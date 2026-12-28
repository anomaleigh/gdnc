# Names an editor-only class, so it does not load in an exported game, as an
# add-on's script that asks Engine.is_editor_hint() before it uses the editor.
class_name FailedScriptTools
extends RefCounted

enum Mode { ONE = 1, TWO }

const NUMBER := 7

static var count := 5
static var untyped = "set"


class Inner:
	static var held := 3

	static func twice(value: int) -> int:
		return value * 2

	func plain() -> int:
		return 8


static func icon(name: String, mode := Mode.TWO) -> String:
	if not Engine.is_editor_hint():
		return "none for %s %d" % [name, mode]
	return EditorInterface.get_base_control().name


static func none() -> void:
	print("none ran")
