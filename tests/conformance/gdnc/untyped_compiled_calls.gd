# Calls by name on untyped and engine-typed values holding objects with
# compiled scripts, which release builds make directly: own and inherited
# methods, overrides, engine methods the script lacks, default arguments,
# static functions, and _ready with @onready members.
class Base:
	var total := 0
	func step(d, scale = 1):
		total += d * scale
		return total
	func name_of():
		return "base"
	static func twice(v):
		return v * 2


class Derived extends Base:
	func name_of():
		return "derived " + super.name_of()


class Ready extends Node:
	@onready var label := "ready " + str(get_child_count())
	var runs := 0
	func _ready():
		runs += 1


class OnlyOnready extends Node:
	@onready var label := "onready only"


func call_ready(node):
	node._ready()


func test():
	var b = Base.new()
	var d = Derived.new()
	var r: RefCounted = d
	for i in 3:
		b.step(i)
		d.step(i, 10)
	print(b.step(1), " ", d.step(1, 2), " ", r.step(0))
	print(b.name_of(), " | ", d.name_of(), " | ", r.name_of())
	print(b.twice(21), " ", d.get_class(), " ", d.has_method("step"), " ", r.is_class("RefCounted"))
	var values: Array = [b, d, "text", Vector2(3, 4)]
	for v in values:
		if v is Base:
			print(v.name_of(), " ", v.step(5))
		else:
			print(v.length())
	var ready = Ready.new()
	ready.add_child(Node.new())
	ready._ready()
	print(ready.label, " ", ready.runs)
	ready.free()
	var only = OnlyOnready.new()
	call_ready(only) # No _ready: the @onready members are set, then the call fails.
	print(only.label)
	only.free()
