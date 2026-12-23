# Static variables the code of constant_resource_code_data.notest.gd reads.
extends RefCounted

static var factor := _make_factor()
static var names: Array[String] = ["a", "b", "c"]
static var _count := 40


static func _make_factor() -> int:
	return 2


static func next() -> int:
	_count += 2
	return _count
