# Used by circular_load_order.gd.
const A_B = preload("res://gdnc/circular_load_order_b.notest.gd")
const A_C = preload("res://gdnc/circular_load_order_c.notest.gd")

static var list_a: Array = say_a([A_C.show_c()])


static func say_a(value: Array) -> Array:
	print("a = ", value)
	return value


static func show_a() -> String:
	return "a" + str(list_a.size())


const K_a = 1
var typed_a: A_C = null


func member_a():
	return A_B.new().label_b()


func label_a() -> int:
	return K_a
