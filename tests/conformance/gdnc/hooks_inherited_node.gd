# _get(), _set(), _notification(), _to_string() and the other hooks, each at
# some levels of a chain of classes only: asked through the engine.
class A extends Node:
	var log_: Array[String] = []
	func _get(p): log_.append("A get " + p); return null if p != &"gA" else "A"
	func _set(p, v): log_.append("A set " + p); return p == &"gA"
	func _get_property_list(): return [{"name": "gA", "type": TYPE_STRING, "usage": PROPERTY_USAGE_DEFAULT}]
	func _property_can_revert(p): return p == &"gA"
	func _property_get_revert(p): return "rA" if p == &"gA" else null
	func _validate_property(p): if p.name == "xA": p.usage |= PROPERTY_USAGE_READ_ONLY
	func _notification(w): if w >= 5000 or w == NOTIFICATION_PREDELETE: print("A note ", w)
	func _to_string(): return "<A>"
	@export var xA := 1
class B extends A:
	func _get(p): log_.append("B get " + p); return null if p != &"gB" else "B"
	func _set(p, v): log_.append("B set " + p); return p == &"gB"
	func _get_property_list(): return [{"name": "gB", "type": TYPE_STRING, "usage": PROPERTY_USAGE_DEFAULT}]
	func _property_can_revert(p): return p == &"gB"
	func _property_get_revert(p): return "rB" if p == &"gB" else null
	func _validate_property(p): if p.name == "xB": p.usage |= PROPERTY_USAGE_READ_ONLY
	func _notification(w): if w >= 5000 or w == NOTIFICATION_PREDELETE: print("B note ", w)
	func _to_string(): return "<B>"
	@export var xB := 1
class Bare extends B:
	@export var xBare := 1
class Str extends Bare:
	func _get(p): log_.append("Str get " + p); return null if p != &"gStr" else "Str"
	func _to_string(): return "<Str>"
	@export var xStr := 1
class Plain extends Node:
	var log_: Array[String] = []
	@export var xPlain := 1
class Late extends Plain:
	func _get(p): log_.append("Late get " + p); return null if p != &"gLate" else "Late"
	func _set(p, v): log_.append("Late set " + p); return p == &"gLate"
	func _property_can_revert(p): return p == &"gLate"
	func _notification(w): if w >= 5000 or w == NOTIFICATION_PREDELETE: print("Late note ", w)
	@export var xLate := 1
func test():
	for c in [A, B, Bare, Str, Plain, Late]:
		var o = c.new()
		var t: Object = o
		if c == Plain or c == Late: print(str(o).begins_with("<"))
		else: print(o, " ", str(t), " %s" % o, " ", [o])
		for p in ["gA", "gB", "gBare", "xA", "xPlain", "nothing"]:
			print(p, " ", o.get(p), " ", p in o, " ", o.property_can_revert(p), " ", o.property_get_revert(p))
			o.set(p, 9)
			print(t.get(p))
		for q in o.get_property_list():
			if q.name.begins_with("g") or q.name.begins_with("x"): print(q.name, " ", q.type, " ", q.usage)
		print(o.log_)
		o.notification(5000)
		o.notification(5001, true)
		if o is Node:
			var twin = o.duplicate()
			print(twin.get_script() == c, twin.get("xA"))
			twin.free()
			o.free()
	print("done")
