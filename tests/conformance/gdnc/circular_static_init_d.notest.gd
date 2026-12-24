# Used by circular_static_init.gd.
extends "res://gdnc/circular_static_init_b.notest.gd"


const FROM_C = preload("res://gdnc/circular_static_init_c.notest.gd")
const LIMIT_D = FROM_C.LIMIT_C + 1

static var any_d = note_d("any", [C.show_c()])
static var list_d: Array = [note_d("list", C.show_c())]
static var map_d: Dictionary = {"d": LIMIT_D}
static var typed_d: Dictionary[String, int] = {"d": LIMIT_D}
static var bytes_d: PackedByteArray = [1, 2]
static var count_d: int = LIMIT_D


static func note_d(what: String, value: Variant) -> Variant:
	print("d.", what, " = ", value)
	return value


static func show_d() -> String:
	return str(any_d, list_d, map_d, typed_d, bytes_d, count_d, InnerD.made_d)


class InnerD:
	static var made_d = say_d(LIMIT_D * 2)

	static func say_d(value: int) -> int:
		print("d.inner made = ", value)
		return value
