# Engine results the engine keeps on the heap (a packed array, an Array, a
# Dictionary, a NodePath), from methods and property getters, stored in an
# untyped and a typed local, a member and an array element, and read in a
# loop. Each is what the engine returned: a packed array is copied when
# written, an Array the engine shares stays shared, as interpreted.
extends Node

var held = null
var held_points: PackedVector2Array


func test():
	var line := Line2D.new()
	line.points = PackedVector2Array([Vector2(1, 2), Vector2(3, 4)])
	var shape := Polygon2D.new()
	shape.polygons = [PackedInt32Array([0, 1, 2])]
	var remote := RemoteTransform2D.new()
	remote.remote_path = NodePath("../Target")

	var points := line.points
	var untyped = line.points
	held = line.points
	held_points = line.points
	var list := [line.points, shape.polygons, remote.remote_path]
	print(points, " ", untyped, " ", held, " ", held_points, " ", list)
	points.append(Vector2(5, 6))
	print(points.size(), " ", line.points.size(), " ", untyped.size())

	var polygons = shape.polygons
	polygons.append(PackedInt32Array([1]))
	print(polygons.size(), " ", shape.polygons.size())

	var path: NodePath = remote.remote_path
	print(path, " ", path.get_name_count(), " ", type_string(typeof(remote.remote_path)))

	var info := Engine.get_version_info()
	print(info["major"] >= 4, " ", type_string(typeof(info)))
	var date = Time.get_datetime_dict_from_unix_time(86400)
	print(date)

	var count := 0
	for i in 3:
		var hours := Time.get_datetime_dict_from_unix_time(i * 3600)
		count += hours["hour"]
		count += line.points.size()
	print(count)
	line.free()
	shape.free()
	remote.free()
