# What a function's variables still hold as it returns is released in the
# order of their stack slots: the arguments, then the variables as they are
# declared (GDScriptFunction::call()'s end).
class Told:
	var name := ""

	func _init(p_name: String) -> void:
		name = p_name

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed ", name)


signal resumed


func at_end(p_first: Told, p_second) -> void:
	var third := Told.new("typed")
	var number := 1
	var fourth = Told.new("untyped")
	var fifth := [Told.new("in an array")]
	if p_first != null:
		var inner_a := Told.new("inner typed")
		var inner_b = Told.new("inner untyped")
		print(inner_a != inner_b)
	print("block done")
	var sixth: RefCounted = Told.new("engine class")
	print(third != fourth, p_second != null, fifth.size(), number, sixth != null)


func early(p_stop: bool) -> int:
	var first := Told.new("first")
	var second := Told.new("second")
	if p_stop:
		var third := Told.new("third")
		var fourth := Told.new("fourth")
		print(first != second, third != fourth)
		return 1
	var fifth := Told.new("fifth")
	return 2 if fifth != null else 3


func in_loop() -> void:
	var before := Told.new("before the loop")
	for each: Told in [Told.new("loop one"), Told.new("loop two")]:
		var inside := Told.new("inside")
		print(each.name, inside != before)
		if each.name == "loop two":
			return


func reassigned(p_first: Told, p_second: Told) -> void:
	var third := Told.new("third")
	p_first = Told.new("new first")
	p_second = Told.new("new second")
	print(p_first != p_second, third != null)


func late(p_first: bool) -> Told:
	var second: Told
	var first: Told
	if p_first:
		first = Told.new("first set, second declared")
		second = Told.new("second set, first declared")
	print(first != second)
	return second


func waits() -> void:
	var first := Told.new("waited first")
	var second = Told.new("waited second")
	await resumed
	var third := Told.new("waited third")
	print(first != second, third != null)


func dropped() -> void:
	var first := Told.new("dropped first")
	var second = Told.new("dropped second")
	var third := [Told.new("dropped third")]
	await resumed
	print(first, second, third)


func captured() -> Callable:
	var first := Told.new("captured first")
	var second = Told.new("captured second")
	var third := Told.new("captured third")
	return func() -> bool: return third != first and second != null


func test():
	at_end(Told.new("argument typed"), Told.new("argument untyped"))
	print("--- early")
	print(early(true))
	print(early(false))
	print("--- loop")
	in_loop()
	print("--- reassigned")
	reassigned(Told.new("old first"), Told.new("old second"))
	print("--- late")
	print(late(true).name)
	print("--- coroutine")
	waits()
	resumed.emit()
	print("--- captured")
	var callable := captured()
	print(callable.call())
	callable = Callable()
	print("--- dropped")
	dropped()
	for connection in resumed.get_connections():
		resumed.disconnect(connection.callable)
	print("--- end")
	var one := Told.new("test one")
	var two = Told.new("test two")
	print(one != two)
