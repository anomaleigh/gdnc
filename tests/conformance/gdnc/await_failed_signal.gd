# Awaiting a signal of null: a release build reports the error and goes on
# with the rest of the function, as Godot's does (a debug build stops there).
# It waited, without end, for an empty signal.

class Walker:
	extends RefCounted
	signal arrived

	func arrival() -> Signal:
		return arrived


var member: Walker


func untyped(walker) -> void:
	await walker.arrived
	print("after untyped")


func typed(walker: Walker) -> void:
	await walker.arrived
	print("after typed")


func native(player: AnimationPlayer) -> void:
	await player.animation_finished
	print("after native")


func of_member() -> String:
	await member.arrived
	return "after member"


func called(walker) -> void:
	await walker.arrival()
	print("after call")


func called_typed(walker: Walker) -> void:
	await walker.arrival()
	print("after typed call")


func result(walker: Walker) -> void:
	var value = await walker.arrived
	print("result ", value)


func in_loop(walker: Walker) -> void:
	for i in 2:
		await walker.arrived
		print("loop ", i)


func late(first: Walker, walker: Walker) -> void:
	await first.arrived
	await walker.arrived
	print("after late")


func working(walker: Walker) -> void:
	await walker.arrived
	print("arrived")


func test() -> void:
	untyped(null)
	typed(null)
	native(null)
	print(await of_member())
	called(null)
	called_typed(null)
	result(null)
	in_loop(null)
	var walker := Walker.new()
	late(walker, null)
	working(walker)
	walker.arrived.emit()
	print("end")
