# Calling _ready() runs the @onready initialisers first, however it is
# called: GDScriptInstance::callp() runs them for the name `_ready`, and a
# script's call of its own method goes through callp() too. A super call
# runs the base's function directly, so it does not. `await _ready()`
# calls it the same way.
class Base extends Node:
	var count := 0
	@onready var base_ready := next("base")

	func next(what: String) -> String:
		count += 1
		return "%s %d" % [what, count]

	func _ready():
		print("base _ready: ", base_ready)


class Self extends Base:
	@onready var own_ready := next("own")

	func _ready():
		print("_ready: ", own_ready, ", ", base_ready)

	func again():
		_ready()
		self._ready()
		call("_ready")
		var callable := _ready
		callable.call()

	func from_super():
		super._ready()

	func awaited():
		await _ready()


func test():
	var node := Self.new()
	node._ready()
	node.again()
	node.from_super()
	await node.awaited()
	# A virtual method is not one the engine binds, so its nil result is
	# no "void" error (OPCODE_CALL_RETURN asks ClassDB::get_method()).
	var untyped: Variant = node
	print(untyped._ready())
	print(node.own_ready, ", ", node.base_ready)
	node.free()
