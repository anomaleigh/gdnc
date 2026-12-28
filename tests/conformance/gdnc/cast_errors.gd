# A cast of a value that is no object: each kind of class has its own message.
class Item:
	var id := 1


func to_inner_class(value: Variant) -> void:
	var _item := value as Item


func to_engine_class(value: Variant) -> void:
	var _node := value as Node


func test():
	to_inner_class(5)
	to_engine_class("text")
