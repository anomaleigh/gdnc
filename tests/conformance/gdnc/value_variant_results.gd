# Methods of value types returning a Variant (Plane.intersect_3(),
# intersects_ray(), intersects_segment(), AABB.intersects_ray() and
# intersects_segment(): a Vector3 or null) called through the engine's
# method on native storage: hits and misses, into targets holding a String
# or an object (its reference count shows the release), a typed target, a
# discarded result, and untyped arguments.
class Counted:
	extends RefCounted


func test():
	var floor_plane := Plane(Vector3.UP, 0)
	var wall := Plane(Vector3.RIGHT, 2)
	var side := Plane(Vector3.BACK, -1)
	var box := AABB(Vector3(-1, -1, -1), Vector3(2, 2, 2))
	var counted := Counted.new()
	var any = counted
	any = floor_plane.intersects_ray(Vector3(0, 5, 0), Vector3.DOWN)
	print(any, " ", typeof(any), " ", counted.get_reference_count())
	any = "text"
	any = floor_plane.intersects_ray(Vector3(0, 5, 0), Vector3.UP)
	print(any)
	any = floor_plane.intersects_segment(Vector3(1, 1, 1), Vector3(1, -1, 1))
	print(any)
	any = floor_plane.intersects_segment(Vector3(1, 1, 1), Vector3(1, 2, 1))
	print(any)
	any = floor_plane.intersect_3(wall, side)
	print(any)
	any = floor_plane.intersect_3(floor_plane, side)
	print(any)
	for origin in [Vector3(-5, 0, 0), Vector3(-5, 3, 0)]:
		any = box.intersects_ray(origin, Vector3.RIGHT)
		print(any)
		any = box.intersects_segment(origin, origin + Vector3(10, 0, 0))
		print(any)
	var hit: Vector3 = box.intersects_ray(Vector3(-5, 0, 0), Vector3.RIGHT)
	print(hit)
	floor_plane.intersects_ray(Vector3(0, 5, 0), Vector3.DOWN)
	var loose_from = Vector3(0, 5, 0)
	var loose_dir = Vector3.DOWN
	print(floor_plane.intersects_ray(loose_from, loose_dir), " ", box.intersects_segment(loose_from, loose_dir))
