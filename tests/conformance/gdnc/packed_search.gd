# `x in` a packed array of numbers, typed (gdnc::packed_has()) and not
# (packed_find()): found at every place of arrays shorter than, equal to and
# longer than the blocks they are compared in, and not found; the value
# converted to the element type first; NaN and negative zero.

func untyped(a, b):
	return a in b

func places():
	for size in [0, 1, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65, 130]:
		var bytes := PackedByteArray()
		var int32s := PackedInt32Array()
		var int64s := PackedInt64Array()
		var float32s := PackedFloat32Array()
		var float64s := PackedFloat64Array()
		for i in size:
			bytes.append(i)
			int32s.append(i)
			int64s.append(i)
			float32s.append(i * 0.5)
			float64s.append(i * 0.1)
		var found := [0, 0, 0, 0, 0, 0]
		for i in range(-3, size + 3):
			found[0] += int(i in bytes) * (i + 1)
			found[1] += int(i in int32s) * (i + 1)
			found[2] += int(i in int64s) * (i + 1)
			found[3] += int(i * 0.5 in float32s) * (i + 1)
			found[4] += int(i * 0.1 in float64s) * (i + 1)
			found[5] += int(i in float32s) * (i + 1)
			assert(untyped(i, int32s) == (i in int32s))
			assert(untyped(i * 0.1, float64s) == (i * 0.1 in float64s))
		print(size, " ", found)

func converted():
	var bytes := PackedByteArray([44, 0, 255])
	print(300 in bytes, -212 in bytes, 45 in bytes, -1 in bytes)
	var int32s := PackedInt32Array([5, -7, -2147483648])
	print(4294967301 in int32s, 2147483648 in int32s, 6 in int32s)
	var float32s := PackedFloat32Array([16777216.0, 0.1, INF, 0.0])
	print(16777217 in float32s, 0.1 in float32s, 1e300 in float32s, -0.0 in float32s, 0.2 in float32s)
	var float64s := PackedFloat64Array([9007199254740992.0, NAN, -0.0])
	print(9007199254740993 in float64s, NAN in float64s, 0 in float64s, 1.0 in float64s)
	# A float in integers, truncated by the engine.
	var value := 5.5
	print(value in int32s, value in bytes)
	print(1 in PackedInt64Array(), not (1 in PackedInt64Array([1])))
	# NaN in whole blocks of NaN, and one number after them.
	var nans := PackedFloat32Array()
	nans.resize(40)
	nans.fill(NAN)
	var nan := NAN
	print(nan in nans, 2.0 in nans)
	nans.append(2.0)
	print(nan in nans, 2.0 in nans)

func test():
	places()
	converted()
