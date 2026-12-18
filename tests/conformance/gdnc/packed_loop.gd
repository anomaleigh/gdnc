# Numeric packed locals in simple loops. Shared storage, a resize and
# negative indexes must still behave like ordinary indexed access.
func test():
	var bytes := PackedByteArray([0, 0, 0])
	var i := 0
	while i < 3:
		bytes[i] = i + 255
		i += 1
	var total := 0
	for j in range(-3, 3):
		total += bytes[j]
	print(bytes, " ", total)
	var alias := bytes
	for j in range(3):
		bytes[j] = j
	print(bytes, " ", alias)
	var other := PackedInt32Array([1, 2, 3])
	for j in range(3):
		other.resize(j + 1)
		other[j] = j + 4
	print(other)
	var floats := PackedFloat32Array([0.0, 0.0])
	for j in range(2):
		floats[j] = 0.1
	var sum := 0.0
	for j in range(2):
		sum += floats[j]
	print(sum)
	out_of_bounds()
	print("done")


func out_of_bounds():
	var values := PackedInt64Array([0])
	for j in range(2):
		values[j] = 1
