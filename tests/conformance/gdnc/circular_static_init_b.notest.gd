# Used by circular_static_init.gd.
extends "res://gdnc/circular_static_init_a.notest.gd"


const FROM_A = preload("res://gdnc/circular_static_init_a.notest.gd")
const LIMIT_B = FROM_A.LIMIT_A + 1

static var any_b = note_b("any", [E.show_e()])
static var list_b: Array = [note_b("list", E.show_e())]
static var map_b: Dictionary = {"b": LIMIT_B}
static var typed_b: Dictionary[String, int] = {"b": LIMIT_B}
static var bytes_b: PackedByteArray = [1, 2]
static var count_b: int = LIMIT_B


static func note_b(what: String, value: Variant) -> Variant:
	print("b.", what, " = ", value)
	return value


static func show_b() -> String:
	return str(any_b, list_b, map_b, typed_b, bytes_b, count_b, InnerB.made_b)


class InnerB:
	static var made_b = say_b(LIMIT_B * 2)

	static func say_b(value: int) -> int:
		print("b.inner made = ", value)
		return value
