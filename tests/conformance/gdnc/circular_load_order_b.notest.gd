# Used by circular_load_order.gd.
extends "res://gdnc/circular_load_order_a.notest.gd"

const B_A = preload("res://gdnc/circular_load_order_a.notest.gd")

static var list_b: Array = say_b([B_A.show_a()])


static func say_b(value: Array) -> Array:
	print("b = ", value)
	return value


static func show_b() -> String:
	return "b" + str(list_b.size())


const K_b = B_A.K_a + 1
var typed_b: B_A = null


func typed_make_b() -> B_A:
	return B_A.new()


func member_b():
	return B_A.new().label_a()


func label_b() -> int:
	return K_b
