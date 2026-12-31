# See the type_places_*.gd tests.
const Alias = Deep
enum Mode { A, B = 5 }
class Kid2:
	func _to_string(): return "Kid2"
class Deep:
	func _to_string(): return "Deep"
	class Deeper extends Kid2:
		var z = 1
