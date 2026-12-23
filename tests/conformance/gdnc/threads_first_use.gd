# Eight threads released at once into the same compiled functions, none of
# which has run before: what compiled code looks up or makes on first use
# (engine methods and properties, constants, names, classes, static variables,
# operators on untyped values) is then made by several threads at a time. Each
# works on its own objects, so every thread gives the same result.
extends Node

const THREADS := 8
const NAMES: Array[StringName] = [&"alpha", &"beta", &"gamma"]
const TABLE := {"one": 1, 2: "two", &"three": [3, 3.5]}


class Counter:
	static var made := {"text": "made once", "list": [1, 2, 3]}
	signal counted(value: int)
	var total := 0
	var seen: Array[int] = []

	func _init(start: int) -> void:
		total = start
		var list := seen
		counted.connect(func(value): list.append(value * 2))

	func add(value: int) -> int:
		total += value
		counted.emit(total)
		return total

	func wait_for(value: int) -> int:
		var got: int = await counted
		seen.append(got + value)
		return got + value


class Louder extends Counter:
	func add(value: int) -> int:
		return super(value * 3)


static var shared_text := "static " + str(Counter.made.size())

var gate := Semaphore.new()


func test():
	for round in 3:
		var threads: Array[Thread] = []
		for i in THREADS:
			var thread := Thread.new()
			thread.start(work.bind(round))
			threads.append(thread)
		for i in THREADS:
			gate.post()
		var results := {}
		for thread in threads:
			results[thread.wait_to_finish()] = true
		print(results.size(), " ", results.keys()[0])


func work(round: int) -> String:
	gate.wait()
	match round:
		0:
			return engine_use()
		1:
			return script_use()
	return value_use()


func engine_use() -> String:
	var node := Node2D.new()
	node.position = Vector2(3, 4)
	node.position.x += 2.0
	node.name = "node%d" % 7
	node.set_meta("key", TABLE)
	var child: Node = Sprite2D.new()
	node.add_child(child)
	child.set("offset", Vector2(1, 2))
	var untyped = child
	untyped.z_index = 5
	var gradient := Gradient.new()
	gradient.add_point(0.5, Color.RED)
	var text := "%s %s %s %s %d" % [node.position, node.name, child.get("offset"), untyped.z_index, gradient.get_point_count()]
	text += " %s %s" % [child.get_parent() == node, ClassDB.class_exists("Node3D")]
	node.free()
	return text


func script_use() -> String:
	var counter: Counter = Louder.new(1)
	var waiting := [0]
	var later := func(): waiting[0] = await counter.wait_for(10)
	later.call()
	counter.add(2)
	var untyped = Counter.new(5)
	untyped.add(1)
	return "%s %s %s %s %s %s" % [counter.total, counter.seen, waiting, untyped.total, Counter.made, shared_text]


func value_use() -> String:
	var parts := PackedStringArray()
	for i in 5:
		parts.append(str(i * 7 - 9))
	var counts := {}
	for name in NAMES:
		counts[name] = counts.get(name, 0) + 1
	var mixed = 3
	mixed = mixed * 1.5
	mixed = [mixed, "text", &"name", Vector2i(1, 2) * 2]
	return "%s %s %s %s %s %s" % [", ".join(parts), counts, mixed, TABLE["one"], &"beta" in NAMES, snappedf(PI, 0.01)]
