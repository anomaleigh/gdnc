# Values of the plain value types (Vector4, Transform3D, Projection...)
# computed into untyped variables and temporaries: an element read by
# index, a property, an operator's, constructor's and method's result. Each
# replaces what the target held (an int, a String, an object, whose
# reference count shows its release, a value of the same or another type)
# and reads back as the value.
class Counted:
	extends RefCounted


func test():
	var projection := Projection(Vector4(1, 2, 3, 4), Vector4(5, 6, 7, 8), Vector4(9, 10, 11, 12), Vector4(13, 14, 15, 16))
	var transform := Transform3D.IDENTITY.translated(Vector3(1, 2, 3))
	var basis := Basis.from_euler(Vector3(0.1, 0.2, 0.3))
	var t2 := Transform2D(0.5, Vector2(4, 5))
	var counted := Counted.new()
	var k := 2
	var r: Vector4
	for i in 4:
		r = projection[i]
		print(r)
	var any = "text"
	for i in 2:
		any = projection[k]
		print(any, " ", typeof(any))
		any = counted
		any = t2[1]
		print(any, " ", typeof(any), " ", counted.get_reference_count())
		any = basis[0]
		print(any, " ", typeof(any))
		any = transform
		any = transform.origin
		print(any, " ", typeof(any))
		any = transform
		any = transform * transform
		print(any, " ", typeof(any))
		any = projection
		any = transform.basis
		print(any, " ", typeof(any))
		any = 7
		any = Vector2(1, 2) + Vector2(3, 4)
		print(any, " ", typeof(any))
		any = "text"
		any = Color(0.1, 0.2, 0.3)
		print(any, " ", typeof(any))
		any = transform.inverse()
		print(any, " ", typeof(any))
		any = projection
		any = Projection.IDENTITY * projection
		print(any, " ", typeof(any))
		any = Rect2(1, 2, 3, 4).grow(1)
		print(any, " ", typeof(any))
		any = Quaternion(basis)
		print(any, " ", typeof(any))
		any = AABB(Vector3(), Vector3(1, 1, 1)).merge(AABB(Vector3(2, 2, 2), Vector3(1, 1, 1)))
		print(any, " ", typeof(any))
		var untyped = Vector3i(1, 2, 3) * 2
		print(untyped, " ", typeof(untyped))
	var element = projection[k]
	element.x = 100.0
	print(element, " ", projection[k])
	var copy = transform
	copy = transform.translated(Vector3(1, 1, 1))
	print(copy, " ", transform)
