# Another script as a value and a type (Phase 3a): `new()`, `is`, `as`, and
# parameters, locals, members and return values typed with a script, which
# must reject an object of another class at runtime, as interpreted.
var member: ValueHelper


func take(helper: ValueHelper) -> int:
	return helper.doubled() if helper != null else -1


func give(value) -> ValueHelper:
	return value


func test():
	var helper := ValueHelper.new()
	print(helper.amount, " ", helper.doubled())
	var other = self
	print(helper is ValueHelper, " ", other is ValueHelper, " ", null is ValueHelper)
	print(helper as ValueHelper == helper, " ", other as ValueHelper == null)
	var typed: ValueHelper = ValueHelper.make(5)
	print(take(typed), " ", take(null))
	member = typed
	print(member.amount)
	var untyped = typed
	typed = untyped
	print(give(typed).amount)
	print(give(RefCounted.new())) # Runtime error: wrong return type.
	print("after give")
	test_dynamic()
	test_wrong_assignment()
	test_wrong_argument()


# A script held in an untyped variable: new() and `is` go through the
# script resource at runtime.
func test_dynamic():
	var script = ValueHelper
	var made = script.new()
	print(made.amount, " ", made is ValueHelper, " ", script.new() is ValueHelper)
	print(load("res://gdnc/script_value_helper.notest.gd").new().doubled())


func test_wrong_assignment():
	var value = RefCounted.new()
	var typed: ValueHelper = value # Runtime error.
	print("not reached ", typed)


func test_wrong_argument():
	var value = RefCounted.new()
	take(value) # Runtime error.
