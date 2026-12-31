# See script_questions.gd.
class_name ScriptQuestions
extends Node
signal moved(from: Vector2, to)
enum Mode { A, B = 5 }
const LIMIT = 3
const Alias = Deep
@export var speed := 2.5
@export_range(0, 9) var level: int = 4
var plain
static var shared: Array[int] = [1]
@rpc("any_peer", "call_local", "reliable", 2)
func sync(a: int, b := "x") -> int:
	return a
@rpc
func ping():
	pass
static func make(n: int = 2) -> int:
	return n
class Deep:
	var v := 2
	class Deeper:
		static func hit() -> int:
			return 7
class Kid extends ScriptQuestions:
	signal grew
	@export var size := 1
	func sync(a: int, b := "y") -> int:
		return a + 1
