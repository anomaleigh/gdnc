# Reference-counted objects are freed exactly where the interpreter frees
# them. Compiled code counts references itself where the engine would do
# nothing else (gdnc::try_reference() and try_unreference() in
# bridge/src/gdnc_runtime.h): above 2, or from 1 for an object with no
# extension, bindings or other language's script; the rest goes to the
# engine. Copies, reassignment, containers, arguments, results and threads
# must all release each object once, at the same point, with or without a
# binding (a compiled object's Signal or Callable of itself makes one) or an
# interpreted script.
class Tracked:
	signal poked
	var label := ""

	func own_signal() -> Signal:
		return poked

	func _init(p_label: String) -> void:
		label = p_label

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed ", label)


func pass_through(value: Tracked) -> Tracked:
	var kept := value
	return kept


func copies(value: Tracked, count: int) -> int:
	var held: Array[Tracked] = []
	for i in count:
		held.append(value)
	var local := value
	for i in count:
		local = held[i]
	return held.size()


var shared: Tracked
var thread_total := 0
var thread_mutex := Mutex.new()


func copy_shared(_index: int) -> void:
	var held: Array[Tracked] = []
	for i in 2000:
		held.append(shared)
		var local := shared
		local = held[i]
	thread_mutex.lock()
	thread_total += held.size()
	thread_mutex.unlock()


func test() -> void:
	var a := Tracked.new("a")
	var b := a
	a = null
	print("a cleared")
	b = null
	print("b cleared")

	var c := Tracked.new("c")
	c = Tracked.new("c2")
	print("c reassigned")
	c = null

	var list: Array[Tracked] = [Tracked.new("in list")]
	var first := list[0]
	list.clear()
	print("list cleared")
	first = null
	print("first cleared")

	var d := pass_through(Tracked.new("d"))
	print("passed through ", d.label)
	d = null

	var e := Tracked.new("e")
	print("copies ", copies(e, 50))
	print("e still here: ", e.label)
	e = null
	print("e cleared")

	shared = Tracked.new("shared")
	var weak: WeakRef = weakref(shared)
	var group := WorkerThreadPool.add_group_task(copy_shared, 4)
	WorkerThreadPool.wait_for_group_task_completion(group)
	print("thread copies ", thread_total)
	shared = null
	print("shared released, gone: ", weak.get_ref() == null)

	var bound := Tracked.new("bound")
	var bound_signal := bound.own_signal()
	var bound_list: Array[Tracked] = [bound, bound, bound]
	bound = null
	print("bound signal ", bound_signal.get_name())
	bound_list.clear()
	print("bound list cleared")
	bound_signal = Signal()
	print("bound signal cleared")

	var script := GDScript.new()
	script.source_code = "extends RefCounted\nvar label := \"\"\nfunc _notification(what):\n\tif what == NOTIFICATION_PREDELETE:\n\t\tprint(\"freed \", label)\n"
	script.reload()
	var foreign = script.new()
	foreign.label = "foreign"
	var foreign_list: Array = [foreign, foreign]
	foreign = null
	var again = foreign_list[0]
	foreign_list.clear()
	print("foreign list cleared")
	again = null
	print("foreign cleared")
