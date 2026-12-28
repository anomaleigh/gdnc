# A script that does not load in an exported game (it names an editor-only
# class) has no functions, static variables or inner classes there: a script
# that uses them directly gets the errors it gets for any missing name.
func test():
	print("number ", number())
	print("mode ", mode())
	print("icon ", icon())
	call_none()
	print("callable ", callable())
	print("count ", count())
	set_count()
	print("untyped ", untyped())
	set_untyped()
	print("made ", made())
	print("inner ", inner() == null)
	print("inner twice ", inner_twice())
	print("inner held ", inner_held())
	print("inner made ", inner_made())
	print("is ", is_one(self))
	print("list ", list())
	print("child icon ", child_icon())
	print("child own icon ", child_own_icon())
	print("child count ", child_count())
	print("child base count ", child_base_count())
	print("child plain ", child_plain())
	print("child own ", child_own())
	print("child made ", child_made())


func number():
	return FailedScriptTools.NUMBER


func mode():
	return FailedScriptTools.Mode.TWO


func icon():
	var got = FailedScriptTools.icon("x")
	print("went on")
	return got


func call_none():
	FailedScriptTools.none()
	print("went on after none")


func callable():
	return FailedScriptTools.icon.is_valid()


func count():
	return FailedScriptTools.count


func set_count():
	FailedScriptTools.count = 6
	print("went on after count")


func untyped():
	return FailedScriptTools.untyped


func set_untyped():
	FailedScriptTools.untyped = 1
	print("went on after untyped")


func made():
	return FailedScriptTools.new() != null


func inner():
	return FailedScriptTools.Inner


func inner_twice():
	return FailedScriptTools.Inner.twice(4)


func inner_held():
	return FailedScriptTools.Inner.held


func inner_made():
	return FailedScriptTools.Inner.new().plain()


func is_one(value):
	return value is FailedScriptTools


func list():
	return [FailedScriptTools.icon("a"), FailedScriptTools.icon("b")]


func child_icon():
	return FailedScriptChild.icon("c")


func child_own_icon():
	return FailedScriptChild.own_icon()


func child_count():
	return FailedScriptChild.count


func child_base_count():
	return FailedScriptChild.base_count()


func child_plain():
	return FailedScriptChild.plain()


func child_own():
	return FailedScriptChild.own


func child_made():
	return FailedScriptChild.new().from_instance()
