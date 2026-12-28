# Untyped locals the compiler types, flowing into typed targets of
# another type (members, returns, parameters, typed locals, vector
# members, packed and typed arrays): the untyped value's errors, and in
# release its conversions.

var member_string: String = "s"
var member_node: Node = null
var member_ints: Array[int] = []
var member_float: float = 0.0


func test():
	into_member_string()
	into_member_node()
	into_member_ints()
	print(into_member_float())
	print(return_string())
	print(return_node())
	print(return_ints())
	print(return_vector())
	print(return_bool_from_int())
	into_param_string()
	into_typed_local()
	bool_into_vector_member()
	string_into_vector_member()
	print(float_into_vector2i_member())
	print(float_index_into_array())
	bool_into_packed()
	float_into_packed_int()
	float_into_typed_array()
	print(float_into_native_array())
	bool_into_native_array()
	int_into_string_array()
	print(range_from_float())
	print(range_from_vector())
	print("done")


func into_member_string() -> void:
	var x = 5
	member_string = x
	print(member_string)


func into_member_node() -> void:
	var x = 5
	member_node = x
	print(member_node)


func into_member_ints() -> void:
	var x = 5
	member_ints = x
	print(member_ints)


func into_member_float():
	var x = 5
	member_float = x
	return [member_float, typeof(member_float)]


func return_string() -> String:
	var x = 5
	return x


func return_node() -> Node:
	var x = 5
	return x


func return_ints() -> Array[int]:
	var x = 5
	return x


func return_vector() -> Vector2:
	var x = 1.5
	return x


func return_bool_from_int() -> bool:
	var x = 7
	return x


func takes_string(s: String) -> String:
	return s + "!"


func into_param_string() -> void:
	var x = 5
	print(takes_string(x))


func into_typed_local() -> void:
	var x = 5
	var s: String = x
	print("local ", s)


func bool_into_vector_member() -> void:
	var v = Vector2(1, 2)
	var flag = true
	v.x = flag
	print(v)


func string_into_vector_member() -> void:
	var v = Vector2(1, 2)
	var text = "a"
	v.y = text
	print(v)


func float_into_vector2i_member():
	var v = Vector2i(1, 2)
	var f = 2.75
	v.x = f
	return v


func float_index_into_array():
	var a: Array[int] = [10, 20, 30]
	var f = 1.75
	var g = -1.5
	return [a[f], a[g]]


func bool_into_packed() -> void:
	var p := PackedInt32Array([10, 20])
	var flag = true
	p[0] = flag
	print(p)


func float_into_packed_int() -> void:
	var p := PackedInt32Array([10, 20])
	var f = 2.5
	p[1] = f
	print(p)


func float_into_typed_array() -> void:
	var a: Array[int] = [1, 2]
	var f = 2.5
	a[0] = f
	print(a)
	member_ints = a


func float_into_native_array():
	var a: Array[int] = [1, 2]
	var f = 2.5
	a[0] = f
	return a.size()


func bool_into_native_array() -> void:
	var a: Array[float] = [1.0, 2.0]
	var flag = true
	a[1] = flag
	print(a.size())


func int_into_string_array() -> void:
	var a: Array[String] = ["a"]
	var x = 5
	a[0] = x
	print(a)


func range_from_float():
	var out := []
	var f = 2.5
	for i in range(f):
		out.append(i)
	return out


func range_from_vector() -> Array:
	var out := []
	var v = Vector2(1, 2)
	for i in range(v):
		out.append(i)
	return out
