extends RefCounted
# Used by native_class_value_threads.gd: engine classes as values.


static func classes() -> Array:
	return [Curve3D, Curve2D, Gradient, AStar2D, AStar3D, AStarGrid2D, RandomNumberGenerator, RegEx, JSON, Expression, Marshalls, TriangleMesh, SurfaceTool, MeshDataTool, PCKPacker, ZIPPacker]
