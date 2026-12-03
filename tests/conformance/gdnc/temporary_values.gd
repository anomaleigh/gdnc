# Values that exist only for one statement (`self`, `null` and other
# constants built on the spot) stay alive for as long as compiled code
# reads them: as call arguments, stored into containers and properties.
var held


func keep(value) -> String:
	return type_string(typeof(value))


func test() -> void:
	print(keep(self), " ", keep(null), " ", keep(RID()), " ", keep(Callable()), " ", keep("text"), " ", keep(&"name"))
	var items: Array = [1, 2, 3, 4]
	items[0] = self
	items[1] = null
	items[2] = RID()
	items[3] = &"name"
	print(items[0] == self, " ", items[1], " ", typeof(items[2]) == TYPE_RID, " ", items[3])
	var keyed := {}
	keyed["me"] = self
	keyed[&"key"] = null
	keyed["text"] = "value"
	print(keyed["me"] == self, " ", keyed[&"key"], " ", keyed["text"], " ", keyed.size())
	held = self
	print(held == self)
	held = null
