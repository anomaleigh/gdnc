# A bag of items with a capacity (a setter that clamps it), a signal emitted
# on every change and a static count of the inventories created.
class_name Inventory
extends RefCounted

signal changed(item: Item, count: int)

static var created := 0

var capacity := 2:
	set(value):
		capacity = clampi(value, 1, 10)
var items: Array[Item] = []
var count: int:
	get:
		return items.size()


func _init(p_capacity: int):
	capacity = p_capacity
	created += 1


func add(item: Item) -> bool:
	if count >= capacity:
		return false
	items.append(item)
	changed.emit(item, count)
	return true


func total() -> int:
	var sum := 0
	for item in items:
		sum += item.price
	return sum


static func starter() -> Inventory:
	var inventory := Inventory.new(3)
	inventory.add(Item.new("sword", 10))
	return inventory
