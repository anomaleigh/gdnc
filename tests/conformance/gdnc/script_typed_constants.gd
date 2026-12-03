# Constant containers typed with a script class keep their element script,
# as the interpreter's constants do: empty ones, nested ones, as default
# arguments, and read by name.
class Item:
	var n := 1


const ITEMS: Array[Item] = []
const BY_NAME: Dictionary[String, Item] = {}
const NESTED = [ITEMS]


func count(items := ITEMS) -> int:
	return items.size()


func test():
	print(ITEMS, " ", ITEMS.is_typed(), " ", ITEMS.get_typed_script() == Item, " ", ITEMS.is_read_only())
	print(BY_NAME, " ", BY_NAME.get_typed_value_script() == Item, " ", BY_NAME.get_typed_key_builtin())
	print(NESTED[0].get_typed_script() == Item)
	var by_name: Array = get("ITEMS")
	print(by_name.get_typed_script() == Item, " ", count())
	for method in get_method_list():
		if method.name == "count":
			print(method.default_args[0].get_typed_script() == Item)
