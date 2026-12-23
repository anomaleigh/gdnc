# Threads that copy and drop the same Arrays, Dictionaries, packed arrays,
# Strings, names, Callables and reference-counted objects, which none changes.
# Compiled code counts their references itself (container_refcount(),
# try_reference()): a count that loses a step frees a value in use, or never.
extends Node

const THREADS := 8
const PASSES := 2000


class Held:
	var number := 7


var gate := Semaphore.new()


func test():
	var held := Held.new()
	var weak: WeakRef = weakref(held)
	var array := [1, "two", held]
	var typed: Array[int] = [1, 2, 3]
	var dictionary := {"held": held, "list": typed}
	var packed := PackedInt32Array([4, 5, 6])
	var text := "text %d" % THREADS
	var name := StringName("name %d" % THREADS)
	var callable := func(): return held.number
	run_threads(array, typed, dictionary, packed, text, name, callable)
	print(array.size(), " ", typed, " ", dictionary.size(), " ", packed, " ", text, " ", name, " ", callable.call())
	print("references ", held.get_reference_count())
	array.clear()
	dictionary.clear()
	callable = Callable()
	print("references ", held.get_reference_count())
	held = null
	print("freed ", weak.get_ref() == null)


func run_threads(array: Array, typed: Array[int], dictionary: Dictionary, packed: PackedInt32Array, text: String, name: StringName, callable: Callable) -> void:
	var threads: Array[Thread] = []
	for i in THREADS:
		var thread := Thread.new()
		thread.start(work.bind(array, typed, dictionary, packed, text, name, callable))
		threads.append(thread)
	for i in THREADS:
		gate.post()
	var results := {}
	for thread in threads:
		results[thread.wait_to_finish()] = true
	print(results)


func work(array: Array, typed: Array[int], dictionary: Dictionary, packed: PackedInt32Array, text: String, name: StringName, callable: Callable) -> int:
	gate.wait()
	var total := 0
	for i in PASSES:
		var a := array
		var b = typed
		var c := dictionary
		var d := packed
		var e := text
		var f = name
		var held: Held = a[2]
		var list := [a, b, c, d, e, f, held]
		total += pass_on(list[6], b, d) + e.length() + c.size()
		if i % 100 == 0:
			total += callable.call()
		held = null
		list = []
	return total


func pass_on(held: Held, typed: Array, packed: PackedInt32Array) -> int:
	var again := held
	return again.number + typed[1] + packed[2]
