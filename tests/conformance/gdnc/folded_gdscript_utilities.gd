# GDScript's own constant functions folded where the script loads, as the
# analyser folds them: type_exists() asks the class list of the engine the
# game runs on (an export template has no editor classes, and a game's
# GDExtensions add theirs), and convert() of a float out of an int's range
# converts as that machine's CPU does.
const EDITOR_CLASS := type_exists(&"EditorInterface")
const NODE_CLASS := type_exists(&"Node")
const TOO_BIG = convert(1e19, TYPE_INT)
const TOO_SMALL = convert(-1e19, TYPE_INT)
const NOT_A_NUMBER = convert(NAN, TYPE_INT)
const VECTOR = convert(Vector2(1e19, -2.5), TYPE_VECTOR2I)
const PLAIN = convert(2.75, TYPE_INT)


func test():
	print(EDITOR_CLASS, " ", NODE_CLASS)
	print(type_exists(&"EditorPlugin"), " ", type_exists(&"RefCounted"))
	print(TOO_BIG, " ", TOO_SMALL, " ", NOT_A_NUMBER, " ", VECTOR, " ", PLAIN)
	print(convert(1e19, TYPE_INT) == TOO_BIG)
