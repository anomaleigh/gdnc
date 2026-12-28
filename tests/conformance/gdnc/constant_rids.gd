# A preloaded resource passed, or kept, where a RID is wanted: Godot's
# analyser makes it the resource's RID, which is another at each run.
# Uses constant_rid_mesh.tres.
extends Node

const MESH := preload("constant_rid_mesh.tres")
const KEPT: RID = MESH
const LISTED: Array[RID] = [MESH, preload("constant_rid_mesh.tres")]
const NONE := RID()

var held: RID = MESH


class Inner:
	const OTHER := preload("constant_rid_mesh.tres")


func test():
	var mesh: Mesh = MESH
	var rid := mesh.get_rid()
	print(rid.is_valid(), RenderingServer.mesh_get_surface_count(MESH) >= 0)
	print(same(MESH, rid), same(preload("constant_rid_mesh.tres"), rid), same(Inner.OTHER, rid))
	print(KEPT == rid, held == rid, given() == rid, RID(MESH) == rid)
	print(LISTED.size(), LISTED[0] == rid, LISTED[1] == rid, LISTED.is_read_only())
	print(NONE.is_valid(), NONE == RID(), NONE == rid)
	var local: RID = MESH
	local = Inner.OTHER
	print(local == rid, typeof(local) == TYPE_RID)
	print(defaulted() == rid)


func same(a: RID, b: RID) -> bool:
	return a == b


func given() -> RID:
	return MESH


func defaulted(value: RID = MESH) -> RID:
	return value
