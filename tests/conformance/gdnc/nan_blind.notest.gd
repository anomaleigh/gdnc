# For the inline_* tests: a value's bytes, every float exactly as
# var_to_bytes() writes it, except that every NaN is the same marker,
# whatever its sign. Godot's Windows and x86-64 Linux builds order some sums
# otherwise than compiled code does, which only a NaN's sign shows
# (requirements.md, the sign of a NaN); there the tests compare these bytes,
# so every other bit is still checked.

const COMPONENTS := {TYPE_VECTOR2: 2, TYPE_VECTOR3: 3, TYPE_VECTOR4: 4, TYPE_QUATERNION: 4, TYPE_COLOR: 4}
const ROWS := {TYPE_BASIS: 3, TYPE_TRANSFORM2D: 3, TYPE_PROJECTION: 4}


static func bytes_of(value: Variant) -> PackedByteArray:
	var out := PackedByteArray([typeof(value)])
	match typeof(value):
		TYPE_FLOAT:
			out.append_array("nan".to_utf8_buffer() if is_nan(value) else var_to_bytes(value))
		TYPE_VECTOR2, TYPE_VECTOR3, TYPE_VECTOR4, TYPE_QUATERNION, TYPE_COLOR:
			for i in COMPONENTS[typeof(value)]:
				out.append_array(bytes_of(float(value[i])))
		TYPE_BASIS, TYPE_TRANSFORM2D, TYPE_PROJECTION:
			for i in ROWS[typeof(value)]:
				out.append_array(bytes_of(value[i]))
		TYPE_TRANSFORM3D:
			out.append_array(bytes_of(value.basis))
			out.append_array(bytes_of(value.origin))
		TYPE_AABB, TYPE_RECT2:
			out.append_array(bytes_of(value.position))
			out.append_array(bytes_of(value.size))
		TYPE_PLANE:
			out.append_array(bytes_of(value.normal))
			out.append_array(bytes_of(value.d))
		TYPE_ARRAY:
			for element in value:
				out.append_array(bytes_of(element))
		_:
			out.append_array(var_to_bytes(value))
	return out
