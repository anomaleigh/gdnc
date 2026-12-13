# Godot gives a constant the slot of an earlier one equal to it here, which
# may not be equal on the device (a NaN's sign, a math function's last bit).
# Where one op reads two constants of such a slot, compiled code must know
# which read is of which: Godot parses an assignment's value before its key,
# and a call's arguments before the value it is called on.
# MAC_TAN is tan(0.01) as macOS computes it, to the bit; Linux gives another
# last bit, so there the two are kept apart, and which read is of which
# shows. (A Vector2 holds 32-bit floats, which hide that bit.)
const MAC_TAN = float(0x147b0e05625f96) / float(1 << 59)
# Debug builds refuse this axis and give no rotation, Quaternion(), as
# folded here; release builds compute the rotation.
const TURNED := Quaternion(Vector3(0, 2, 0), 0.5)


static func b(value: Variant) -> String:
	return var_to_bytes(value).hex_encode()


func test() -> void:
	var d := {}
	d[NAN] = INF - INF
	d[1.0] = cos(0)
	print(b(d))
	var t := {}
	t[MAC_TAN] = tan(0.01)
	print(b(t))
	print(b(Vector2(tan(0.01), 0).direction_to(Vector2(MAC_TAN, 0))))
	var other := Quaternion(1, 0, 0, 0)
	print(b(TURNED.slerp(Quaternion(), other.x)), " ", b(Quaternion().slerp(TURNED, other.x)))
	var numbers := [0, 0, 0, 0, 0]
	numbers[4] = 2 ** 2
	print(numbers)
	print(b(Vector2(INF - INF, 1).min(Vector2(NAN, 1))), " ", b(Vector2(NAN, 1).min(Vector2(INF - INF, 1))))
