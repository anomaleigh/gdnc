# Helper for lifecycle.gd: a Node script with _notification, _init with
# arguments and _to_string.
class_name LifecycleHelper
extends Node

var label: String
var amount: int


func _init(p_label: String, p_amount := 1):
	label = p_label
	amount = p_amount
	print("init ", label, " ", amount)


func _notification(what: int) -> void:
	if what == NOTIFICATION_PREDELETE:
		print("predelete ", label)
	elif what == NOTIFICATION_READY:
		print("ready ", label)
	elif what == NOTIFICATION_PARENTED:
		print("parented ", label)


func _to_string() -> String:
	return "<LifecycleHelper %s>" % label
