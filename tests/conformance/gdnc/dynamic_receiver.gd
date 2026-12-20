# A dynamic call site can alternate between this class and a different
# implementation of the same name. Check the ordinary lookup after a hit.
class Other:
	func points(value: int) -> int:
		return 3 * value


func points(value: int) -> int:
	return 2 * value


func test() -> void:
	var other := Other.new()
	for receiver in [self, other, self, other]:
		print(receiver.points(7))
