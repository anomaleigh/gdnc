# When objects are freed within a statement, and as later variables take the
# stack slots GDScript left them in (found by fuzz.py --lifetimes).
class Told:
	var name := ""
	var child: Told

	func _init(p_name: String, p_child: Told = null) -> void:
		name = p_name
		child = p_child

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed ", name)

	func give(value):
		return value

	func swap_child(value: Told) -> Told:
		var old := child
		child = value
		return old


signal resumed


func show(value) -> String:
	return value.name if value is Told else type_string(typeof(value))


func same_told(value: Told) -> Told:
	return value


# The variable's old object goes before the statement's temporaries.
func assigned(p0) -> void:
	p0 = Told.new("a", Told.new("child of a"))
	p0 = Told.new("b", Told.new("child of b")).swap_child(null)
	print("p0 is ", show(p0))
	for i in 2:
		var typed: Told = Told.new("c%d" % i, Told.new("child of c%d" % i)).swap_child(null)
		print("typed is ", show(typed))


# A return's temporaries go after the variables, first to last.
func returned(n: int, p0: Told) -> Told:
	var local := Told.new("local")
	print(local.name)
	return [p0, Told.new("d").give(Told.new("e"))][n % 2]


# A match keeps its value in a slot of its own.
func matched(p1: Told) -> void:
	var list = [p1, Told.new("f")]
	match list:
		[var x, var y]:
			print(x.name, y.name)
	var after: Told = same_told(p1)
	list = null
	print("list gone")
	for i in range(2):
		print(i)
	print(after.name)


# The slots of a loop in one branch, taken by a number in the other.
func branches(n: int) -> void:
	for x in [Told.new("g"), Told.new("h")]:
		print(x.name)
	if n % 2 == 0:
		for y in [Told.new("i")]:
			print(y.name)
	else:
		var vector := Vector2(n, 1)
		print(vector)
		var number := n * 0.5
		print(number)
		var text := str(n)
		print(text)
	print("end of branches")


# A loop whose variable has a type holds each element in a fourth slot.
func converted(p1: Array) -> void:
	for key in { "k": Told.new("j") }:
		print(key)
	for i in 2:
		for typed: Told in p1.duplicate():
			print(typed.name)
		var number := i + 1
		print(number)
	print("end of converted")


# A coroutine's arguments: one reference each, as on GDScript's stack.
func waiting(p0: Told, p1: Array) -> void:
	print(p0.get_reference_count(), " ", p1[0].get_reference_count())
	await resumed
	print(p0.get_reference_count(), " ", p1[0].get_reference_count())
	p0 = Told.new("k")
	print("end of waiting")


func test():
	print("--- assigned")
	assigned(null)
	print("--- returned")
	print(show(returned(0, Told.new("given"))))
	print(show(returned(1, Told.new("given"))))
	print("--- matched")
	matched(Told.new("given"))
	print("--- branches")
	branches(0)
	branches(1)
	print("--- converted")
	converted([Told.new("element")])
	print("--- waiting")
	waiting(Told.new("given"), [Told.new("in list")])
	resumed.emit()
	print("--- end")
