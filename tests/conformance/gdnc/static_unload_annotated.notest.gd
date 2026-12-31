@static_unload
# See static_unload.gd.
static var calls := 0


static func add() -> int:
	calls += 1
	return calls
