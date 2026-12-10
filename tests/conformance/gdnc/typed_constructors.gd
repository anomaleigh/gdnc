# Value types constructed from typed arguments of exactly one of their
# constructors' types, through that constructor's pointer (emit_construct()):
# Plane, Quaternion, Basis, Transform2D, Transform3D, Projection, Rect2,
# Rect2i, AABB from their parts and from each other, int and float from a
# String (one that is not a number too), a Basis from a quaternion that is
# not normalized; Arrays, packed arrays, Strings, StringNames and NodePaths
# from each other (gdnc::Constructed), a copy unshared from its source
# where the engine's is; and untyped values of a type made into that type
# (construct_call()'s copy), Arrays and Dictionaries shared as the engine
# shares them, packed arrays not.
func test():
	var up := Vector3(0.0, 1.0, 0.0)
	var a := Vector3(1.0, 2.0, 3.0)
	var b := Vector3(-1.0, 0.5, 2.0)
	var c := Vector3(0.0, -2.0, 1.0)
	var angle := 0.75
	var quaternion := Quaternion(up, angle)
	var basis := Basis(quaternion)
	var transform := Transform3D(basis, a)
	var projection := Projection(transform)
	var columns := Projection(Vector4(1.0, 0.0, 0.0, 0.0), Vector4(0.0, 2.0, 0.0, 0.0), Vector4(0.0, 0.0, 3.0, 0.0), Vector4(1.0, 2.0, 3.0, 1.0))
	print(Plane(a, b), " ", Plane(up), " ", Plane(a, b, c), " ", Plane(up, a))
	print(quaternion, " ", Quaternion(a, b), " ", Quaternion(basis), " ", Quaternion(up, angle))
	print(basis, " ", Basis(up, angle), " ", Basis(a, b, c))
	print(Transform2D(angle, Vector2(1.0, 2.0)), " ", Transform2D(angle, Vector2(2.0, 3.0), 0.25, Vector2(4.0, 5.0)))
	print(Transform3D(projection), " ", Transform3D(a, b, c, up), " ", Projection(transform), " ", columns)
	print(Rect2(Rect2i(1, 2, 3, 4)), " ", Rect2i(Rect2(1.5, 2.5, 3.5, 4.5)), " ", AABB(a, b))
	var text := "12.75"
	var whole := "42"
	var parsed_float := float(text)
	var parsed_int := int(whole)
	var junk := "x1"
	print(parsed_float, " ", parsed_int, " ", float(junk), " ", int(junk), " ", typeof(parsed_float), " ", typeof(parsed_int))
	var skewed := Quaternion(1.0, 2.0, 3.0, 4.0)
	print(Basis(skewed))
	var packed := PackedInt32Array([1, 2, 3])
	var listed := Array(packed)
	var back := PackedInt32Array(listed)
	listed.append(4)
	back.append(5)
	var name := StringName(text)
	var path := NodePath(whole)
	var named := String(name)
	print(packed, " ", listed, " ", back, " ", name, " ", path, " ", named, " ", typeof(name), " ", typeof(path))
	var untyped_basis = basis
	var untyped_array = [1, 2]
	var untyped_dictionary = {"k": 1}
	var untyped_packed = PackedInt32Array([7])
	var copied_basis = Basis(untyped_basis)
	var copied_array = Array(untyped_array)
	var copied_dictionary = Dictionary(untyped_dictionary)
	var copied_packed = PackedInt32Array(untyped_packed)
	copied_array.append(3)
	copied_dictionary["j"] = 2
	copied_packed.append(8)
	print(copied_basis == basis, " ", untyped_array, " ", untyped_dictionary, " ", untyped_packed, " ", copied_packed)
	print("end")
