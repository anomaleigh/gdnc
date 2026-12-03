# Helper for inheritance.gd: a base class with members, statics, a signal, a
# notification hook and methods that call methods subclasses override.
class_name InheritanceBase

signal hurt(amount: int)

static var created := 0

var hp := 10
var log_lines: Array[String] = []


func _init(start := 10):
	hp = start
	created += 1
	log_lines.append("base _init %d" % start)


func damage(amount: int) -> int:
	hp -= amount
	hurt.emit(amount)
	return describe() # Overridden in subclasses: the override must run.


func describe() -> int:
	return hp


func kind() -> String:
	return "base"


func _notification(what: int) -> void:
	if what == NOTIFICATION_PREDELETE:
		print("base predelete")
