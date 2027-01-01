# A _get() of an extending script is asked for a signal or function of the
# script it extends, used by name on `self`: GDScriptInstance::get() goes
# through the scripts one by one, each one's _get() after its own names.
class Base:
	signal told(value)
	var made := use(answer)
	var early: Variant = kept()

	func use(callable: Callable) -> String:
		return str(callable.call())

	func kept() -> Variant:
		return told

	func answer() -> int:
		return 1

	func run() -> void:
		told.emit(1)
		self.told.emit(2)
		told.connect(heard)
		told.emit(3)
		var signal_: Variant = told
		var callable: Variant = answer
		print(signal_ is Signal, " ", callable.call() if callable is Callable else callable)
		print(made, " ", early is Signal)

	func heard(value: int) -> void:
		print("heard ", value)

	func wait() -> void:
		print("waited ", await told)


# Its own names come before its _get(), the ones it extends after.
class Asked extends Base:
	signal own

	func _get(property: StringName) -> Variant:
		print("_get ", property)
		return null

	func mine() -> void:
		print(own is Signal, " ", mine is Callable, " ", told is Signal, " ", answer is Callable)


class Below extends Asked:
	func lower() -> void:
		print(own is Signal, " ", told is Signal)


class Answers extends Base:
	signal other(value)

	func _get(property: StringName) -> Variant:
		if property == &"told":
			return other
		if property == &"answer":
			return func() -> int: return 42
		return null


# With _validate_property() an object's script instance is of another kind.
class Validated extends Answers:
	func _validate_property(_property: Dictionary) -> void:
		pass


func test() -> void:
	Base.new().run()
	var asked := Asked.new()
	asked.run()
	asked.mine()
	var below := Below.new()
	below.run()
	below.lower()
	var answers := Answers.new()
	answers.other.connect(func(value: int) -> void: print("other ", value))
	answers.run()
	answers.wait()
	answers.other.emit(9)
	var validated := Validated.new()
	validated.other.connect(func(value: int) -> void: print("validated other ", value))
	validated.run()
	var plain := Base.new()
	plain.wait()
	plain.told.emit(8)
