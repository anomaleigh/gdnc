# The entry point depends on the override. A coroutine can also return
# immediately, so exercise both its immediate result and a real suspension.
class Score:
	func points(value: int) -> int:
		return value + 1


class DoubleScore extends Score:
	func points(value: int) -> int:
		return value * 2


class WaitingScore extends Score:
	signal resumed

	func points(value: int) -> int:
		if value < 0:
			await resumed
		return value


func test() -> void:
	var waiting := WaitingScore.new()
	var scores: Array[Score] = [Score.new(), DoubleScore.new(), waiting]
	for score in scores:
		print(score.points(3))
	var base: Score = waiting
	base.points(-1)
	print(waiting.resumed.get_connections().size())
	waiting.resumed.emit()
	print(waiting.resumed.get_connections().size())
