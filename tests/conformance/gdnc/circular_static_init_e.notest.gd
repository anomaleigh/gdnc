# Used by circular_static_init.gd.
extends "res://gdnc/circular_static_init_c.notest.gd"


const FROM_D = preload("res://gdnc/circular_static_init_d.notest.gd")
const LIMIT_E = FROM_D.LIMIT_D + 1

static var any_e = note_e("any", [D.show_d()])
static var list_e: Array = [note_e("list", D.show_d())]
static var map_e: Dictionary = {"e": LIMIT_E}
static var typed_e: Dictionary[String, int] = {"e": LIMIT_E}
static var bytes_e: PackedByteArray = [1, 2]
static var count_e: int = LIMIT_E


static func note_e(what: String, value: Variant) -> Variant:
	print("e.", what, " = ", value)
	return value


static func show_e() -> String:
	return str(any_e, list_e, map_e, typed_e, bytes_e, count_e, InnerE.made_e)


class InnerE:
	static var made_e = say_e(LIMIT_E * 2)

	static func say_e(value: int) -> int:
		print("e.inner made = ", value)
		return value
