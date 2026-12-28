# When a function's objects are freed around loops, early returns, defaults,
# parameters written over, awaits, matches and lambdas: Godot releases its
# stack from the first slot up as the function returns, and a `for`'s list and
# counter have slots of their own just after the loop's variable
# (GDScriptByteCodeGenerator::start_for()), which nothing clears before then.
class Told:
	var name := ""

	func _init(p_name: String) -> void:
		name = p_name

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed ", name)


class Lister:
	var each_name := "iterated"
	var at := 0

	func _iter_init(_arg) -> bool:
		at = 0
		return true

	func _iter_next(_arg) -> bool:
		at += 1
		return at < 3

	func _iter_get(_arg) -> Variant:
		return Told.new("from iterator %d" % at)

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed lister")


signal resumed


func natural(p_list) -> void:
	var before := Told.new("before")
	for each in p_list:
		var inside = Told.new("inside " + str(each.name))
		if each.name == "skip":
			continue
		print(each.name, inside.name)
	print("after loop ", before.name)


func nested() -> int:
	var a := Told.new("a")
	for x in [Told.new("x1"), Told.new("x2")]:
		var b := Told.new("b")
		for y: Told in [Told.new("y1"), Told.new("y2")]:
			var c := Told.new("c")
			if y.name == "y2":
				print(a.name, b.name, c.name, x.name)
				return 1
	return 0


func nested_dictionary() -> Variant:
	var a = Told.new("a")
	for x in { Told.new("key one"): Told.new("value one"), Told.new("key two"): Told.new("value two") }:
		var b = Told.new("b")
		while b != null:
			var c = Told.new("c")
			return [a, c]
	return null


func over_iterator() -> void:
	var a = Told.new("a")
	for x in Lister.new():
		var b = Told.new("b")
		if x.name.ends_with("1"):
			print(a.name, b.name)
			return


func broken() -> void:
	var a := Told.new("a")
	for x: Told in [Told.new("x1"), Told.new("x2")]:
		var b := Told.new("b")
		if a != b:
			break
	print("broken out")
	var i := 0
	while i < 2:
		var c := Told.new("c%d" % i)
		i += 1
		if i == 2 and c != null:
			break
	print("while done")


func returned() -> Told:
	var a := Told.new("ret a")
	var b := Told.new("ret b")
	for x in [a]:
		if x != null:
			return a
	return b


func defaults(p_a: Told = Told.new("default a"), p_b = Told.new("default b"), p_c: Array = [Told.new("default c")]) -> void:
	var local := Told.new("local")
	print(p_a.name, p_b.name, p_c.size(), local.name)


func counted(p_a: RefCounted, p_b, p_c: Told) -> void:
	print(p_a.get_reference_count(), " ", p_b.get_reference_count(), " ", p_c.get_reference_count())
	p_a = p_c
	print(p_c.get_reference_count(), " ", p_a.get_reference_count())


func swapped(p_a: Told, p_b: Told) -> Told:
	var kept := p_a
	p_a = p_b
	p_b = kept
	print(p_a.name, p_b.name)
	return p_a


func changed_list(p_list: Array) -> void:
	var local := Told.new("local")
	p_list = [Told.new("new element")]
	print(p_list.size(), local.name)


static func fixed(p_a, p_b) -> void:
	var c = Told.new("c")
	p_b = Told.new("new b")
	print(p_a.name, p_b.name, c.name)


func waiting_loop() -> void:
	var a := Told.new("wait a")
	for x: Told in [Told.new("wait x1"), Told.new("wait x2")]:
		var b := Told.new("wait b " + x.name)
		await resumed
		print("resumed ", x.name, b.name)
		if x.name == "wait x2":
			return
	print(a.name)


func waiting_args(p_a: Told, p_b) -> void:
	var c := Told.new("wait c")
	p_b = Told.new("wait new b")
	await resumed
	print(p_a.name, p_b.name, c.name)


func matched(value: Variant) -> void:
	var a := Told.new("match a")
	match value:
		[var x, var y]:
			var b := Told.new("match b")
			print(x.name, y.name, b.name)
			return
	print(a.name)


func fails(p_a: Variant) -> void:
	var a := Told.new("fail a")
	var b := Told.new("fail b")
	if a != b:
		print(p_a.missing)
	print("not reached")


func test():
	print("--- natural")
	natural([Told.new("one"), Told.new("skip"), Told.new("two")])
	print("--- nested")
	print(nested())
	print("--- dictionary")
	var pair = nested_dictionary()
	print(pair.size())
	pair = null
	print("--- iterator")
	over_iterator()
	print("--- broken")
	broken()
	print("--- returned")
	print(returned().name)
	print("--- defaults")
	defaults()
	defaults(Told.new("given a"))
	print("--- counted")
	counted(RefCounted.new(), Told.new("counted b"), Told.new("counted c"))
	var held := Told.new("held")
	counted(held, held, held)
	print("--- swapped")
	print(swapped(Told.new("swap a"), Told.new("swap b")).name)
	print("--- changed list")
	changed_list([Told.new("old element")])
	call("changed_list", [Told.new("old element by name")])
	print("--- fixed")
	fixed(Told.new("a"), Told.new("b"))
	print("--- waiting")
	waiting_loop()
	resumed.emit()
	resumed.emit()
	waiting_args(Told.new("wait arg a"), Told.new("wait arg b"))
	resumed.emit()
	print("--- matched")
	matched([Told.new("m1"), Told.new("m2")])
	print("--- lambda")
	var one := Told.new("captured one")
	var two := Told.new("captured two")
	var action := func(p_a: Told) -> void:
		var in_lambda := Told.new("in lambda")
		p_a = Told.new("lambda new a")
		print(p_a.name, in_lambda.name, two.name, one.name)
	one = null
	two = null
	action.call(Told.new("lambda a"))
	action = Callable()
	print("--- fails")
	fails(Told.new("fail argument"))
	print("--- end")
