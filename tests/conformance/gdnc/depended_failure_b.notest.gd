# Depends on a script that does not load in an exported game.
extends RefCounted

const Failing = preload("res://gdnc/depended_failure_a.notest.gd")

static var table: Dictionary[String, int] = {"a": 1}
static var names: Array[String] = ["x"]
static var plain: Array = [1]
static var text := "set"
static var name_value := &"set"
static var count := 5
static var vector := Vector2(1, 2)


static func describe() -> String:
	return "%s %s %s %s %s %s %s %s %s" % [table, table.is_typed(), names, names.is_typed(), plain, text, name_value, count, vector]


func value() -> int:
	return 7
