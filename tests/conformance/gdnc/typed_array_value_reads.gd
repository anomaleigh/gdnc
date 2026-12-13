# Elements of typed Arrays of vectors, colours and the other value types
# read into a variable or temporary of their type (gdnc::array_get()):
# types the Variant holds in place (Vector2, Vector2i, Color, Rect2,
# Vector3, Quaternion, Plane) and on the heap (Transform2D, Basis, AABB,
# Transform3D, Projection), negative indices, a member, an element changed
# between reads, a coroutine, and reads out of bounds (the target as it
# was, in release).
class Ticker:
	extends RefCounted
	signal tick


var path: Array[Vector2] = [Vector2(1, 2), Vector2(-3, 0.5), Vector2(4, 4)]


func length_of(points: Array[Vector2]) -> float:
	var total := 0.0
	for i in range(1, points.size()):
		total += points[i].distance_to(points[i - 1])
	return total


func waits(colours: Array[Color], ticker: Ticker) -> void:
	var first: Color = colours[0]
	await ticker.tick
	print(first.lerp(colours[-1], 0.5))


func test():
	print(length_of(path), " ", path[-1] - path[0], " ", path[1].x)
	var cells: Array[Vector2i] = [Vector2i(1, 2), Vector2i(-5, 9)]
	var colours: Array[Color] = [Color.RED, Color(0.25, 0.5, 0.75, 1.0)]
	var rects: Array[Rect2] = [Rect2(0, 0, 4, 2), Rect2(1, 1, 1, 1)]
	var spots: Array[Vector3] = [Vector3(1, 0, -1), Vector3.UP]
	var turns: Array[Quaternion] = [Quaternion(Vector3.UP, 0.5)]
	var planes: Array[Plane] = [Plane(Vector3.UP, 2.0)]
	print(cells[1] * 2, " ", colours[-1].inverted(), " ", rects[0].intersects(rects[1]), " ", spots[0].cross(spots[1]), " ", turns[0].get_euler().y, " ", planes[0].distance_to(spots[0]))
	var xforms: Array[Transform2D] = [Transform2D(0.5, Vector2(3, 4)), Transform2D.IDENTITY]
	var bases: Array[Basis] = [Basis(Vector3.UP, 1.0)]
	var boxes: Array[AABB] = [AABB(Vector3(-1, -1, -1), Vector3(2, 2, 2))]
	var xforms3: Array[Transform3D] = [Transform3D(Basis.IDENTITY, Vector3(1, 2, 3))]
	var projections: Array[Projection] = [Projection.IDENTITY]
	var moved: Transform2D = xforms[0]
	xforms[0] = xforms[1]
	print(moved.origin, " ", xforms[0].origin, " ", bases[0].get_euler().y, " ", boxes[-1].get_volume(), " ", xforms3[0].origin, " ", projections[0].determinant())
	var first: Vector2 = path[0]
	path[0] = Vector2(9, 9)
	print(first, " ", path[0])
	var ticker := Ticker.new()
	waits(colours, ticker)
	colours[-1] = Color.BLUE
	ticker.tick.emit()
	print(read_past_end(path))
	print(read_heap_past_start(xforms))
	print("end")


func read_past_end(points: Array[Vector2]) -> Vector2:
	var kept := Vector2(7, 7)
	kept = points[3] # Runtime error.
	return kept


func read_heap_past_start(xforms: Array[Transform2D]) -> Vector2:
	var kept := Transform2D(0.0, Vector2(5, 5))
	kept = xforms[-3] # Runtime error.
	return kept.origin
