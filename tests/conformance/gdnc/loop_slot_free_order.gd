# A finished loop's last element and its list stay in their stack slots until
# another block's variable, or another loop, takes those: that is when the
# objects only they hold are freed, whatever type the new variable has.
class Told:
	var name := ""

	func _init(p_name: String) -> void:
		name = p_name

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed ", name)


signal resumed


func numbers_after() -> void:
	for x in [Told.new("one"), Told.new("two")]:
		print(x.name)
	print("loop done")
	if true:
		var a := 1
		print("a")
		var b := 2.0
		print("b")
		var c := 3
		print("c")
		var d := Vector2(a, b)
		print(d, c)
	print("end numbers")


func untyped_after() -> void:
	for x in [Told.new("one"), Told.new("two")]:
		print(x.name)
	print("loop done")
	if true:
		var a = 1
		print("a")
		var b = 2.0
		print("b")
		var c = "c"
		print(c)
		var d = [a, b]
		print(d)
	print("end untyped")


func ranges_after() -> void:
	for x: Told in [Told.new("one"), Told.new("two")]:
		print(x.name)
	print("loop done")
	for i in range(2):
		print(i)
	for i in 2:
		print(i)
	for i in [7, 8]:
		print(i)
	for i in "ab":
		print(i)
	print("end ranges")


func again() -> void:
	for i in 2:
		for x in { Told.new("key %d" % i): 1 }:
			print(x.name)
		print("inner done")
		var after := i
		print(after)
	print("end again")


func waiting() -> void:
	for x in [Told.new("one"), Told.new("two")]:
		print(x.name)
	print("loop done")
	if true:
		var a := 1
		var b := 2
		var c := 3
		print(a, b, c)
		await resumed
	print("end waiting")


func empty_loop() -> void:
	for x in [Told.new("held")] as Array[Told]:
		print(x.name)
	for y in []:
		print(y)
	print("end empty")


func test():
	print("--- numbers")
	numbers_after()
	print("--- untyped")
	untyped_after()
	print("--- ranges")
	ranges_after()
	print("--- again")
	again()
	print("--- waiting")
	waiting()
	resumed.emit()
	print("--- empty")
	empty_loop()
