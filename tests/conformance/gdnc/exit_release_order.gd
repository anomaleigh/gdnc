# As the game quits (GDScriptLanguage::finish()): the static variables
# release what they hold, each object told while its script still runs, then
# the instances a reference cycle kept lose their scripts, the last script
# made first and its newest instance first.
class Told:
	var name := ""

	func _init(p_name: String) -> void:
		name = p_name

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed ", name)


class Other:
	static var a := Told.new("other a")
	static var b := Told.new("other b")


class Loop:
	var name := ""
	var other: Loop
	var told: Told

	func _init(p_name: String) -> void:
		name = p_name
		told = Told.new("told of " + p_name)

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			print("freed loop ", name)


static var a := Told.new("a")
static var b = Told.new("b")
static var c := [Told.new("c")]


func test():
	print(Other.a.name)
	var one := Loop.new("one")
	one.other = Loop.new("two")
	one.other.other = one
	print("done")
