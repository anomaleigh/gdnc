# An int vector divided by a float zero, untyped: a debug build reports the
# division by zero; a release build's interpreter divides as float vectors
# (the validated evaluator it caches), giving infinities. Typed, both builds
# divide as float vectors.
func divided(vector, by):
	return vector / by


func test():
	print(divided(Vector2i(1, -2), 0.0))
	print(divided(Vector3i(1, 0, 3), 0.0))
	print(divided(Vector4i(1, 2, -3, 4), 0.0))
	var typed := Vector2i(3, 4)
	var zero := 0.0
	print(typed / zero)
	print(divided(Vector2i(4, 6), 2.0))
