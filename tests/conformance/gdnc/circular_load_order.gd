# Scripts in a circle that read each other's constants and use each other as
# types: each initialises its static variables when GDScript does, which loads
# only what a script's own compile named (gdnc_compiler.cpp: load_as_started()).
const A = preload("res://gdnc/circular_load_order_a.notest.gd")
const C = preload("res://gdnc/circular_load_order_c.notest.gd")
const B = preload("res://gdnc/circular_load_order_b.notest.gd")


func test():
	print(A.show_a())
	print(C.show_c())
	print(B.show_b())
