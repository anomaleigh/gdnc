# `in` a packed array, untyped (gdnc::evaluate_native_in()): the operand
# converted to the element type as Vector::find() converts it (an int
# truncated into bytes and int32s, rounded into floats; a float truncated
# into integers where that is defined), NaN, negative zero, an empty array,
# Strings made at run time, and a StringName (the engine's). Each place
# keeps the types of its first run, so each pair has its own.

func int_in_bytearray(a, b):
	return a in b

func float_in_bytearray(a, b):
	return a in b

func int_in_int32array(a, b):
	return a in b

func float_in_int32array(a, b):
	return a in b

func int_in_int64array(a, b):
	return a in b

func float_in_int64array(a, b):
	return a in b

func int_in_float32array(a, b):
	return a in b

func float_in_float32array(a, b):
	return a in b

func int_in_float64array(a, b):
	return a in b

func float_in_float64array(a, b):
	return a in b

func vector2_in_vector2array(a, b):
	return a in b

func vector3_in_vector3array(a, b):
	return a in b

func color_in_colorarray(a, b):
	return a in b

func vector4_in_vector4array(a, b):
	return a in b

func string_in_stringarray(a, b):
	return a in b

func stringname_in_stringarray(a, b):
	return a in b

func run():
	var made := "a" + "bc"
	var int_in_bytearray_array = PackedByteArray([44, 0, 255])
	print("int_in_bytearray ", [int_in_bytearray(300, int_in_bytearray_array), int_in_bytearray(44, int_in_bytearray_array), int_in_bytearray(-212, int_in_bytearray_array), int_in_bytearray(45, int_in_bytearray_array), int_in_bytearray(0, int_in_bytearray_array)], int_in_bytearray(300, PackedByteArray()))
	var float_in_bytearray_array = PackedByteArray([44, 0, 255])
	print("float_in_bytearray ", [float_in_bytearray(44.9, float_in_bytearray_array), float_in_bytearray(-0.9, float_in_bytearray_array), float_in_bytearray(255.99, float_in_bytearray_array), float_in_bytearray(43.999, float_in_bytearray_array), float_in_bytearray(0.0, float_in_bytearray_array)], float_in_bytearray(44.9, PackedByteArray()))
	var int_in_int32array_array = PackedInt32Array([5, -7, -2147483648])
	print("int_in_int32array ", [int_in_int32array(4294967301, int_in_int32array_array), int_in_int32array(-7, int_in_int32array_array), int_in_int32array(2147483648, int_in_int32array_array), int_in_int32array(6, int_in_int32array_array)], int_in_int32array(4294967301, PackedInt32Array()))
	var float_in_int32array_array = PackedInt32Array([5, -7, 2147483647, -2147483648])
	print("float_in_int32array ", [float_in_int32array(5.5, float_in_int32array_array), float_in_int32array(-7.999, float_in_int32array_array), float_in_int32array(2147483647.5, float_in_int32array_array), float_in_int32array(-2147483648.9, float_in_int32array_array), float_in_int32array(4.0, float_in_int32array_array)], float_in_int32array(5.5, PackedInt32Array()))
	var int_in_int64array_array = PackedInt64Array([9223372036854775807, -1])
	print("int_in_int64array ", [int_in_int64array(9223372036854775807, int_in_int64array_array), int_in_int64array(-1, int_in_int64array_array), int_in_int64array(3, int_in_int64array_array)], int_in_int64array(9223372036854775807, PackedInt64Array()))
	var float_in_int64array_array = PackedInt64Array([-9223372036854775808, -1, 9200000000000000000])
	print("float_in_int64array ", [float_in_int64array(-9223372036854775808.0, float_in_int64array_array), float_in_int64array(-1.5, float_in_int64array_array), float_in_int64array(3.0, float_in_int64array_array), float_in_int64array(9.2e18, float_in_int64array_array)], float_in_int64array(-9223372036854775808.0, PackedInt64Array()))
	var int_in_float32array_array = PackedFloat32Array([16777216.0, 2.0, -0.0])
	print("int_in_float32array ", [int_in_float32array(16777217, int_in_float32array_array), int_in_float32array(2, int_in_float32array_array), int_in_float32array(-3, int_in_float32array_array)], int_in_float32array(16777217, PackedFloat32Array()))
	var float_in_float32array_array = PackedFloat32Array([0.1, 0.0, NAN, INF])
	print("float_in_float32array ", [float_in_float32array(0.1, float_in_float32array_array), float_in_float32array(-0.0, float_in_float32array_array), float_in_float32array(NAN, float_in_float32array_array), float_in_float32array(INF, float_in_float32array_array), float_in_float32array(1e300, float_in_float32array_array), float_in_float32array(2.5, float_in_float32array_array)], float_in_float32array(0.1, PackedFloat32Array()))
	var int_in_float64array_array = PackedFloat64Array([9007199254740992.0, -0.0])
	print("int_in_float64array ", [int_in_float64array(9007199254740993, int_in_float64array_array), int_in_float64array(0, int_in_float64array_array), int_in_float64array(7, int_in_float64array_array)], int_in_float64array(9007199254740993, PackedFloat64Array()))
	var float_in_float64array_array = PackedFloat64Array([0.1, NAN, -INF, 0.1 + 0.2])
	print("float_in_float64array ", [float_in_float64array(0.1, float_in_float64array_array), float_in_float64array(NAN, float_in_float64array_array), float_in_float64array(-INF, float_in_float64array_array), float_in_float64array(0.30000000000000004, float_in_float64array_array), float_in_float64array(0.3, float_in_float64array_array)], float_in_float64array(0.1, PackedFloat64Array()))
	var vector2_in_vector2array_array = PackedVector2Array([Vector2(1, 0), Vector2(NAN, 0)])
	print("vector2_in_vector2array ", [vector2_in_vector2array(Vector2(1, -0.0), vector2_in_vector2array_array), vector2_in_vector2array(Vector2(1, 2), vector2_in_vector2array_array), vector2_in_vector2array(Vector2(NAN, 0), vector2_in_vector2array_array)], vector2_in_vector2array(Vector2(1, -0.0), PackedVector2Array()))
	var vector3_in_vector3array_array = PackedVector3Array([Vector3(1, 2, 3)])
	print("vector3_in_vector3array ", [vector3_in_vector3array(Vector3(1, 2, 3), vector3_in_vector3array_array), vector3_in_vector3array(Vector3(1, 2, 3.0000001), vector3_in_vector3array_array)], vector3_in_vector3array(Vector3(1, 2, 3), PackedVector3Array()))
	var color_in_colorarray_array = PackedColorArray([Color.RED])
	print("color_in_colorarray ", [color_in_colorarray(Color(1, 0, 0), color_in_colorarray_array), color_in_colorarray(Color(1, 0, 0, 0.5), color_in_colorarray_array)], color_in_colorarray(Color(1, 0, 0), PackedColorArray()))
	var vector4_in_vector4array_array = PackedVector4Array([Vector4(1, 2, 3, 4)])
	print("vector4_in_vector4array ", [vector4_in_vector4array(Vector4(1, 2, 3, 4), vector4_in_vector4array_array), vector4_in_vector4array(Vector4(1, 2, 3, 5), vector4_in_vector4array_array)], vector4_in_vector4array(Vector4(1, 2, 3, 4), PackedVector4Array()))
	var string_in_stringarray_array = PackedStringArray(["", "abc", "héllo", "abc".to_upper()])
	print("string_in_stringarray ", [string_in_stringarray("", string_in_stringarray_array), string_in_stringarray("ab", string_in_stringarray_array), string_in_stringarray("abc", string_in_stringarray_array), string_in_stringarray("héllo", string_in_stringarray_array), string_in_stringarray(made, string_in_stringarray_array), string_in_stringarray("ABC", string_in_stringarray_array)], string_in_stringarray("", PackedStringArray()))
	var stringname_in_stringarray_array = PackedStringArray(["abc"])
	print("stringname_in_stringarray ", [stringname_in_stringarray(&"abc", stringname_in_stringarray_array), stringname_in_stringarray(&"x", stringname_in_stringarray_array)], stringname_in_stringarray(&"abc", PackedStringArray()))

func changing(a, b):
	return a in b


func test():
	# Twice: each place records its types on its first run.
	run()
	run()
	# A place first on an int in bytes, then on other types.
	print(changing(1, PackedByteArray([1])), changing(1.0, PackedByteArray([1])), changing("a", PackedStringArray(["a"])), changing(1, [1]), changing(257, PackedByteArray([1])))
