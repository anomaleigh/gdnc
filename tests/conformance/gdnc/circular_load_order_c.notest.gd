# Used by circular_load_order.gd.
extends "res://gdnc/circular_load_order_b.notest.gd"

const C_A = preload("res://gdnc/circular_load_order_a.notest.gd")
const C_B = preload("res://gdnc/circular_load_order_b.notest.gd")

static var list_c: Array = say_c([C_A.show_a()])


static func say_c(value: Array) -> Array:
	print("c = ", value)
	return value


static func show_c() -> String:
	return "c" + str(list_c.size())


const K_c = C_A.K_a + 1


func typed_make_c() -> C_A:
	return C_A.new()


func member_c():
	return C_B.new().label_b()


func label_c() -> int:
	return K_c
