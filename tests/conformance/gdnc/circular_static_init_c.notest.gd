# Used by circular_static_init.gd.
extends "res://gdnc/circular_static_init_a.notest.gd"


const FROM_B = preload("res://gdnc/circular_static_init_b.notest.gd")
const LIMIT_C = FROM_B.LIMIT_B + 1

static var any_c = note_c("any", [show_a()])
static var list_c: Array = [note_c("list", show_a())]
static var map_c: Dictionary = {"c": LIMIT_C}
static var typed_c: Dictionary[String, int] = {"c": LIMIT_C}
static var bytes_c: PackedByteArray = [1, 2]
static var count_c: int = LIMIT_C


static func note_c(what: String, value: Variant) -> Variant:
	print("c.", what, " = ", value)
	return value


static func show_c() -> String:
	return str(any_c, list_c, map_c, typed_c, bytes_c, count_c, InnerC.made_c)


class InnerC:
	static var made_c = say_c(LIMIT_C * 2)

	static func say_c(value: int) -> int:
		print("c.inner made = ", value)
		return value
