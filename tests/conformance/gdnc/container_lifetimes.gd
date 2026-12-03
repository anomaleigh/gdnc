# Arrays and Dictionaries are freed exactly where the interpreter frees them.
# Compiled code counts their references itself while the count stays at 1
# or more (container_refcount() in bridge/src/gdnc_runtime.h); each holds a
# Tracked object, which is freed with its container, to show when that is.
class Tracked:
	var label := ""

	func _init(p_label: String) -> void:
		label = p_label

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed ", label)


func holding(label: String) -> Array:
	return [Tracked.new(label)]


func keyed(label: String) -> Dictionary:
	return {"item": Tracked.new(label)}


var shared: Array
var thread_total := 0
var thread_mutex := Mutex.new()


func copy_shared(_index: int) -> void:
	var held: Array = []
	for i in 2000:
		var local = shared
		held.append(local)
		local = held[i]
	thread_mutex.lock()
	thread_total += held.size()
	thread_mutex.unlock()


func test() -> void:
	var a = holding("a")
	var b = a
	a = null
	print("a cleared")
	b.append(1)
	print("b size ", b.size())
	b = null
	print("b cleared")

	var c = holding("c")
	c = holding("c2")
	print("c reassigned")
	c = c
	print("c self-assigned")
	c = keyed("c3")
	print("c now a dictionary")
	c = null

	var outer = [holding("inner"), Tracked.new("outer")]
	outer = outer[0]
	print("outer replaced by its element, size ", outer.size())
	outer = null

	var d = keyed("d")
	var e = d
	e["other"] = 2
	print("d sees ", d.size(), " keys")
	d = 5
	print("d is an int")
	e = "text"
	print("e is a string")

	var typed: Array[Tracked] = [Tracked.new("typed")]
	var untyped = typed
	typed = []
	print("typed cleared, untyped holds ", untyped.size())
	untyped = null

	shared = holding("shared")
	var group := WorkerThreadPool.add_group_task(copy_shared, 4)
	WorkerThreadPool.wait_for_group_task_completion(group)
	print("thread copies ", thread_total)
	shared = []
	print("shared released")
