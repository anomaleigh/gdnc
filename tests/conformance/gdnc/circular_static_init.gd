# Scripts that preload and extend each other in a circle initialise their
# static variables in the order GDScript loads them in, each file's before its
# inner classes'; and one read before its turn holds its type's empty value.
const B = preload("res://gdnc/circular_static_init_b.notest.gd")
const D = preload("res://gdnc/circular_static_init_d.notest.gd")
const E = preload("res://gdnc/circular_static_init_e.notest.gd")
const A = preload("res://gdnc/circular_static_init_a.notest.gd")


func test():
	print("test")
	print(A.show_a())
	print(B.show_b())
	print(E.show_c())
	print(D.show_d())
	print(E.show_e())
