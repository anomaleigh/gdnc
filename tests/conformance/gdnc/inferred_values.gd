# Untyped locals holding one plain value type (a vector, a Rect2, a
# Color, a Plane, a Quaternion), which are typed and held natively: built
# from constants, constructors and operators; their methods (inline, the
# engine's, an untyped argument of the parameter's type and of another),
# member reads (plain fields, a Color's h, a member of a member) and writes
# (of the member's type, of an int into a float member and a float into an
# int one, compound), as conditions and operands of `and`, `not` and the
# ternary, compared with null, `in` and `is`, in loops; then the cases
# that stay Variants: two types in one local, a value beside an untyped
# operand.


func test():
	print(built(Vector3(1, -2, 0.5)))
	print(methods(Vector3(3, 4, 0), Vector3(0, 1, 0), "x"))
	print(members())
	print(conditions(Vector2.ZERO, 3))
	print(loops(5))
	print(integers(Vector2i(7, -3)))
	print(kept(Vector3(1, 1, 1), 2))
	print("done")


func built(a: Vector3) -> Array:
	var v = Vector3(1, 2, 3)
	var w = Vector3.ZERO
	var c = Vector2(a.x, 1.0)
	var s = a * 2.0
	var r = v + s
	var q = -r / 4
	var same = v == Vector3(1, 2, 3)
	return [v, w, c, s, r, q, same, typeof(v), typeof(c), typeof(same)]


func methods(a: Vector3, b, untyped) -> Array:
	var v = a
	var n = v.normalized()
	var l = v.length()
	var d = v.dot(b)
	var e = v.distance_to(b)
	var t = v.rotated(Vector3.UP, 0.5)
	var m = v.snapped(Vector3(0.5, 0.5, 0.5))
	var lerped = v.lerp(b, 0.25)
	var named = n.min_axis_index()
	var odd = v.posmod(untyped.length() + 1.5)
	return [n, l, d, e, t, m, lerped, named, odd, typeof(l), typeof(t)]


func members() -> Array:
	var v = Vector3(1, 2, 3)
	v.x = 4
	v.y += 1.0
	v.z *= 2
	var y = v.y
	var r = Rect2(1, 2, 3, 4)
	var width = r.size.x
	r.position = Vector2(5, 6)
	r.size.y = 10
	var c = Color(0.25, 0.5, 0.75)
	var hue = c.h
	c.a = 0.5
	c.h = 0.1
	var p = Plane(Vector3.UP, 2)
	p.d -= 1
	var rotation = Quaternion(Vector3.UP, 0.25)
	rotation.w = 1
	var vi = Vector2i(3, 4)
	vi.x = 2.7
	vi.y += 1
	return [v, y, r, width, c, hue, p, rotation, vi, typeof(width), typeof(hue)]


func conditions(zero: Vector2, n: int) -> Array:
	var out := []
	var v = zero
	var w = Vector2(1, 0)
	if v:
		out.append("v")
	if w:
		out.append("w")
	out.append(not v)
	out.append(v and w)
	out.append(w or v)
	out.append(v if w else w)
	out.append([v == null, w != null, w in [Vector2(1, 0)], w is Vector2, str(w), typeof(w)])
	var steps = 0
	while v != Vector2(n, 0):
		v += w
		steps += 1
	out.append([v, steps])
	return out


func loops(n: int) -> Array:
	var sum = Vector2.ZERO
	var out := []
	for i in n:
		var p = Vector2(i, i * 0.5)
		p.x += 1
		sum = sum + p
		var far = p.length() > 2.0
		out.append([p, far])
	out.append(sum)
	return out


func integers(a: Vector2i) -> Array:
	var v = a
	var doubled = v * 2
	var halved = v / 2
	var remainder = v % 4
	var negated = -v
	var biggest = v.max(Vector2i(0, 0))
	var sum = v.x + v.y
	return [doubled, halved, remainder, negated, biggest, sum, typeof(sum)]


func kept(a: Vector3, n: int) -> Array:
	var changing = Vector2(1, 2)
	var first = changing.length()
	changing = a
	var second = changing.length()
	var untyped = a if n > 0 else null
	var beside = Vector3(1, 2, 3)
	var total = beside + untyped
	return [first, second, total, typeof(changing)]
