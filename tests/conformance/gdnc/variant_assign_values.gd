# Typed values of the types a Variant holds by reference (String, arrays,
# packed arrays, Callable, objects...) stored in untyped variables and
# members (gdnc::assign()'s last case): each replaces what the target held,
# releasing it (an object's reference count shows it), and the stored
# value is an independent reference.
class Counted:
	extends RefCounted
	var name := ""


var member


func store(value):
	member = value


func test():
	var text := "text"
	var name := &"name"
	var path := ^"a/b"
	var array := [1, "two"]
	var dictionary := { "key": 3 }
	var bytes := PackedByteArray([1, 2, 3])
	var vectors := PackedVector3Array([Vector3(1, 2, 3)])
	var strings := PackedStringArray(["x", "y"])
	var callable := Callable(self, "store")
	var counted := Counted.new()
	counted.name = "counted"
	var transform := Transform3D.IDENTITY.translated(Vector3(1, 2, 3))
	var any = 1
	for i in 2:
		any = text
		print(any, " ", typeof(any))
		any = name
		print(any, " ", typeof(any))
		any = path
		print(any, " ", typeof(any))
		any = array
		print(any, " ", typeof(any))
		any = dictionary
		print(any, " ", typeof(any))
		any = bytes
		print(any, " ", typeof(any))
		any = vectors
		print(any, " ", typeof(any))
		any = strings
		print(any, " ", typeof(any))
		any = callable
		print(any.get_method(), " ", typeof(any))
		any = counted
		print(any.name, " ", typeof(any), " ", counted.get_reference_count())
		any = transform
		print(any, " ", typeof(any), " ", counted.get_reference_count())
		member = vectors
		member = counted
		print(member.name, " ", counted.get_reference_count())
		member = text
		print(member, " ", counted.get_reference_count())
	for i in 2:
		any = counted
		any = PackedByteArray(array)
		print(any, " ", counted.get_reference_count())
		member = counted
		member = PackedVector3Array(vectors)
		print(member, " ", counted.get_reference_count())
		any = counted
		any = PackedStringArray(strings)
		print(any, " ", counted.get_reference_count())
	var shared = PackedInt32Array([1])
	for i in 3:
		any = i
		any = str(i, "!")
		print(any, " ", typeof(any))
		any = counted
		any = text.to_upper()
		print(any, " ", typeof(any), " ", counted.get_reference_count())
		any = shared
		any = PackedInt32Array([i, i])
		print(any, " ", shared, " ", typeof(any))
		any = strings.slice(0, 1)
		print(any, " ", typeof(any))
	any = bytes
	any.append(4)
	print(bytes, " ", any)
	any = array
	any.append(5)
	print(array, " ", any)
	member = strings
	member.append("z")
	print(strings, " ", member)
