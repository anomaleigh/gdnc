# Helper for static_members.gd: a global class with static variables, static
# functions and a static initialiser, used from another script.
class_name StaticHelper

static var count: int = 1
static var label := "start"
static var untyped = [1, 2]


static func _static_init():
	print("StaticHelper _static_init, count ", count)


static func twice(x: int) -> int:
	return x * 2


static func describe(x):
	return "value %d" % x


static func bump():
	count += 1
	untyped.append(count)
