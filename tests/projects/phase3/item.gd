# An item: a Resource with exported properties, a static registry of the
# items made so far and a virtual property served by _get/_set.
class_name Item
extends Resource

static var made := 0

@export var title := "item"
@export_range(0, 1000) var price := 1

var tags := {}


func _init(p_title := "item", p_price := 1):
	title = p_title
	price = p_price
	made += 1


static func describe_all(items: Array) -> String:
	var parts := PackedStringArray()
	for item: Item in items:
		parts.append(str(item))
	return ", ".join(parts)


func _get(property: StringName):
	if str(property).begins_with("tag_"):
		return tags.get(str(property).trim_prefix("tag_"), false)
	return null


func _set(property: StringName, value) -> bool:
	if str(property).begins_with("tag_"):
		tags[str(property).trim_prefix("tag_")] = value
		return true
	return false


func _to_string() -> String:
	return "%s (%d gold)" % [title, price]
