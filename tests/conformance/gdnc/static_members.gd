# Static members of another script, reached by class_name (Phase 3a): direct
# calls with typed and untyped results, static variables read and written from
# outside and from the helper's own functions, and each script's
# _static_init() running once, the helper's first, before any use.
static var calls := 0


static func _static_init():
	print("static_members _static_init, helper count ", StaticHelper.count)


static func counted() -> int:
	calls += 1
	return calls


func test():
	print(StaticHelper.twice(21))
	print(StaticHelper.describe(3))
	print(StaticHelper.count, " ", StaticHelper.label, " ", StaticHelper.untyped)
	StaticHelper.count += 5
	StaticHelper.bump()
	print(StaticHelper.count, " ", StaticHelper.untyped)
	StaticHelper.label = "changed"
	print(StaticHelper.label)
	counted()
	print(counted(), " ", calls)
	var script = StaticHelper # Untyped: static variables by name at runtime.
	print(script.count, " ", script.label)
	script.count = 40
	print(StaticHelper.count)
	print(StaticHelper.describe("x")) # Runtime error inside the helper: nil result.
