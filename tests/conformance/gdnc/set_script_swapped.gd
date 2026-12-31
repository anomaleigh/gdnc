# Scripts given to an object, swapped and taken away while it runs; copies
# of scripted resources; inst_to_dict(). Helper: script_questions_other.notest.gd.
class One extends Node:
	@export var hp := 5
	var bag = [1]
	signal s1
	func who(): return "one"
	func _init(): print("one init")
class Two extends Node:
	@export var hp := 8
	@export var name2 := "x"
	func who(): return "two" + str(hp)
	func _init(): print("two init")
	func _get(p): return 3 if p == &"ghost" else null
class Res extends Resource:
	@export var a := [1, [2]]
	@export var r: Resource
	@export var d := {"k": [1]}
	func total(): return a.size() + d.size()
class Rec:
	var a = 1
	var b := {"x": [1]}
	static var c = 2
	func f(): return a
func test():
	var n = Node.new()
	print(n.get("hp"), n.has_method("who"))
	n.set_script(One)
	n.hp = 40; n.bag.append(2)
	var held: Callable = n.who
	print(n.who(), n.hp, held.is_valid(), n is One, n.has_signal("s1"))
	n.set_script(Two)
	print(n.who(), n.hp, n.name2, n is One, n is Two, n.has_signal("s1"), n.get("ghost"), n.get("bag"), held.call())
	n.script = null
	print(n.get("hp"), n.has_method("who"), n.get_script(), held.is_valid())
	n.set_script(load("res://gdnc/script_questions_other.notest.gd"))
	print(n.speed, n.level, n.sync(4), n.get_script().get_global_name())
	n.free()
	var r := Res.new()
	r.r = Res.new(); r.a[1].append(3); r.r.d.k.append(5)
	for deep in [false, true]:
		var c: Res = r.duplicate(deep)
		print(c.a, c.r == r.r, c.d, c.total(), c.get_script() == Res)
		c.a[1].append(9)
		print(r.a)
	var rec := Rec.new(); rec.a = 7
	var as_dict := inst_to_dict(rec)
	print(as_dict.keys(), as_dict["@subpath"], as_dict.a)
	var back = dict_to_inst(as_dict)
	print(back is Rec, back.f(), back.b)
	var made = rec.get_script().new()
	print(made.a, made.f(), made.get_script() == Rec, rec.get_script().c)
