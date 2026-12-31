# _enter_tree(), _ready() and notifications of classes extending each other,
# in a tree that is moved, packed, instantiated and duplicated.
# Helper: script_questions_other.notest.gd.
extends Node
class Base extends Node2D:
	static var out := []
	func say(s): out.append(name + ":" + s)
	func _init(): out.append("init")
	func _enter_tree(): say("enter")
	func _ready(): say("ready")
	func _exit_tree(): say("exit")
	func _notification(w):
		if w in [NOTIFICATION_PARENTED, NOTIFICATION_READY, NOTIFICATION_ENTER_TREE, NOTIFICATION_EXIT_TREE, NOTIFICATION_UNPARENTED, NOTIFICATION_POST_ENTER_TREE]: say("n%d" % w)
class Kid extends Base:
	@onready var up = get_parent().name
	func _ready(): say("kid ready " + up)
	func _enter_tree(): super(); say("kid enter")
	func _notification(w): if w == NOTIFICATION_READY: say("kid note")
class Quiet extends Kid:
	var z = 1
class Foreign extends "res://gdnc/script_questions_other.notest.gd".Kid:
	func _ready(): print("foreign ", sync(1), size, speed, LIMIT, shared)
	func sync(a: int, b := "z") -> int: return super(a, b) * 10
func test():
	var root: Node = Engine.get_main_loop().root
	var top := Base.new(); top.name = "top"
	var kid := Kid.new(); kid.name = "kid"
	var quiet := Quiet.new(); quiet.name = "quiet"
	top.add_child(kid); kid.add_child(quiet)
	add_child(top)
	var host := Node.new()
	host.add_child(top) if top.get_parent() == null else top.reparent(host, false)
	print(Base.out); Base.out.clear()
	var holder := SubViewport.new()
	top.request_ready()
	top.owner = null
	var scene := PackedScene.new()
	kid.owner = top; quiet.owner = top
	print(scene.pack(top))
	var again = scene.instantiate()
	print(again.get_child(0).get_script() == Kid, again.get_child(0).get_child(0) is Quiet, again.get_child(0).get_child(0) is Kid)
	print(Base.out); Base.out.clear()
	var f := Foreign.new()
	print(f is ScriptQuestions, f is ScriptQuestions.Kid, f.has_method("ping"), f.make())
	f._ready()
	var copy = f.duplicate()
	print(copy.sync(2), copy.size)
	for n in [f, copy, again, host, holder]: n.free()
	print(Base.out)
	Base.out = []
