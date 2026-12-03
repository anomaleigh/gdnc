# A method used as a Callable in a member's initialiser
# (`var _button := make_button(_on_press)`), as real projects' UI code does,
# and in a function, for comparison.

var on_press := _on_press
var bound := _greet.bind("initialiser")


func _on_press() -> String:
	return "pressed"


func _greet(who: String) -> void:
	print("hello ", who)


func test() -> void:
	print(on_press.call(), " ", on_press.get_method())
	bound.call()
	var local := _on_press
	print(local.call(), " ", local == on_press)
