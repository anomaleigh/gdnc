# Runtime helpers an addon provides, reached by class_name.
class_name TourMath


static func clamp_health(value: int, maximum: int) -> int:
	return clampi(value, 0, maximum)


static func average(values: Array[float]) -> float:
	var sum := 0.0
	for value in values:
		sum += value
	return sum / values.size() if not values.is_empty() else 0.0
