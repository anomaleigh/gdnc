# Value-type literals where a Variant is wanted (array elements, untyped
# call arguments, untyped operands, another object's untyped member): built in place as variables are
# (gdnc::LocalVariant), for every value type a Variant holds in its own
# bytes, and a named constant of each, which may stay a Variant.
const NAMED_VECTOR := Vector3(7, 8, 9)
const NAMED_COLOR := Color(0.25, 0.5, 0.75, 1)


class Holder:
	var value


func untyped(value):
	return [typeof(value), value]


func test():
	var array := [Vector2(1, -2), Vector2i(3, 4), Vector3(0.5, 1e-3, -0.0), Vector3i(-1, 0, 1), Vector4(1, 2, 3, 4), Vector4i(5, 6, 7, 8)]
	array.append_array([Rect2(1, 2, 3, 4), Rect2i(5, 6, 7, 8), Plane(0, 1, 0, 2), Quaternion(0.5, 0.5, 0.5, 0.5), Color(1, 0, 0.5, 0.25), NAMED_VECTOR, NAMED_COLOR])
	for element in array:
		print(typeof(element), " ", element)
	print(untyped(Vector2(1, 2)), untyped(Vector3i(1, 2, 3)), untyped(Rect2i(1, 2, 3, 4)), untyped(Color(0, 1, 0)), untyped(NAMED_VECTOR))
	var any = Vector2(1, 2)
	print(any == Vector2(1, 2), any != Vector2(2, 1), any + Vector2(0.5, 0.5), Vector3(1, 2, 3) in [Vector3(1, 2, 3)], NAMED_COLOR in [Color(0.25, 0.5, 0.75)])
	var holder := Holder.new()
	holder.value = Vector4i(1, 2, 3, 4)
	print(holder.value, " ", typeof(holder.value))
	holder.value = 7
	print(holder.value, " ", typeof(holder.value))
	holder.value = NAMED_COLOR
	print(holder.value, " ", typeof(holder.value))
	var packed = PackedVector3Array([Vector3(1, 2, 3), NAMED_VECTOR])
	packed.append(Vector3(4, 5, 6))
	print(packed)
