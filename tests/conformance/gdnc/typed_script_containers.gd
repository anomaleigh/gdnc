# Typed containers whose element type is a script's, which compiled code
# first compares with an empty container typed with the class's own script
# (gdnc::TypedExample), then by compiled class: `is` tests, typed
# assignments and returns, typed parameters called untyped (accepted or
# refused: an untyped Array or Dictionary is never converted to a script's
# element type, as the interpreter converts only packed arrays), arrays and dictionaries (key, value, or both a
# script's). Refused: a subclass's or base's element type and untyped
# containers. Accepted: an Array typed with the script loaded again with
# ResourceLoader.CACHE_MODE_IGNORE, as exported games take it.
# Helpers: typed_script_containers_item.notest.gd,
# typed_script_containers_child.notest.gd.
const Item = preload("res://gdnc/typed_script_containers_item.notest.gd")
const Child = preload("res://gdnc/typed_script_containers_child.notest.gd")


func takes_items(values: Array[Item]) -> int:
	return values.size()


func takes_named(values: Dictionary[String, Item]) -> int:
	return values.size()


func give_items(values) -> Array[Item]:
	return values


func give_named(values) -> Dictionary[String, Item]:
	return values


func test():
	var items: Array[Item] = [Item.new()]
	var children: Array[Child] = [Child.new()]
	var again: Script = ResourceLoader.load("res://gdnc/typed_script_containers_item.notest.gd", "", ResourceLoader.CACHE_MODE_IGNORE)
	var reloaded := Array([], TYPE_OBJECT, &"RefCounted", again)
	var arrays: Array = [items, children, reloaded, [Item.new()], [], 3]
	for value in arrays:
		print(value is Array[Item], " ", value is Array[Child])

	var named: Dictionary[String, Item] = { "a": Item.new() }
	var by_item: Dictionary[Item, int] = {}
	var both: Dictionary[Item, Child] = {}
	var child_named: Dictionary[String, Child] = {}
	var dictionaries: Array = [named, by_item, both, child_named, { "a": Item.new() }]
	for value in dictionaries:
		print(value is Dictionary[String, Item], " ", value is Dictionary[Item, int], " ", value is Dictionary[Item, Child])

	var takes := Callable(self, "takes_items")
	print(takes.call(items))
	print(Callable(self, "takes_named").call(named))
	print(give_items(items).size(), " ", give_named(named).size())
	var held: Array[Item] = items
	var held_named: Dictionary[String, Item] = named
	print(held.size(), " ", held_named.size())
	refuse_children(children)
	take_reloaded(reloaded)
	refuse_named(child_named)
	refuse_untyped()
	refuse_untyped_named()
	assign_children(children)
	return_children(children)


func refuse_children(p_children):
	print(Callable(self, "takes_items").call(p_children)) # Error: invalid argument.


func take_reloaded(p_reloaded):
	print(Callable(self, "takes_items").call(p_reloaded))


func refuse_named(p_named):
	print(Callable(self, "takes_named").call(p_named)) # Error: invalid argument.


func refuse_untyped():
	print(Callable(self, "takes_items").call([Item.new(), Item.new()])) # Error: invalid argument.


func refuse_untyped_named():
	print(Callable(self, "takes_named").call({ "b": Item.new() })) # Error: invalid argument.


func assign_children(p_children):
	var held: Array[Item] = p_children # Error: typed assignment refused.
	print(held)


func return_children(p_children):
	print(give_items(p_children)) # Error: typed return refused.
