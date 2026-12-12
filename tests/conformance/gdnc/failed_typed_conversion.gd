# A typed variable given a value its type refuses: a debug build stops the
# function with the error. A release build carries on (--release): the
# assignment constructs the value unchecked (ASSIGN_TYPED_BUILTIN), and
# where no constructor of the type takes it the variable keeps its old
# value; a typed return gives the type's empty value
# (RETURN_TYPED_BUILTIN). Untyped and inferred sources alike.

var member_string: String = "start"
var member_vector: Vector2 = Vector2(1, 2)
var member_int: int = 7


func test():
	into_member_string(5)
	into_member_vector(5)
	into_member_int(Vector2(3, 4))
	into_member_inferred()
	print(member_string, " ", member_vector, " ", member_int)
	print(into_local_string(5))
	print(into_local_vector(5))
	print(into_local_int(Vector2(3, 4)))
	print(into_local_bool("x"))
	print(into_local_inferred())
	print(int_from_string("12"), " ", float_from_string("x"), " ", vector_from_vector2i(Vector2i(3, 4)))
	print("[", ret_string(5), "] ", ret_vector(5), " ", ret_int(Vector2(1, 1)), " ", ret_inferred())
	print("done")


func into_member_string(x) -> void:
	member_string = "kept"
	member_string = x


func into_member_vector(x) -> void:
	member_vector = Vector2(5, 6)
	member_vector = x


func into_member_int(x) -> void:
	member_int = 12
	member_int = x


func into_member_inferred() -> void:
	member_string = "kept too"
	var n = 4
	member_string = n


func into_local_string(x) -> String:
	var a: String = "kept"
	a = x
	return a


func into_local_vector(x) -> Vector2:
	var b: Vector2 = Vector2(5, 6)
	b = x
	return b


func into_local_int(x) -> int:
	var c: int = 9
	c = x
	return c


func into_local_bool(x) -> bool:
	var f: bool = true
	f = x
	return f


func into_local_inferred() -> Vector2:
	var b: Vector2 = Vector2(7, 8)
	var n = 3
	b = n
	return b


func int_from_string(x) -> int:
	var c: int = 9
	c = x
	return c


func float_from_string(x) -> float:
	var e: float = 2.5
	e = x
	return e


func vector_from_vector2i(x) -> Vector2:
	var g: Vector2 = Vector2(1, 1)
	g = x
	return g


func ret_string(x) -> String:
	return x


func ret_vector(x) -> Vector2:
	return x


func ret_int(x) -> int:
	return x


func ret_inferred() -> String:
	var n = 6
	return n
