# Used by circular_static_init.gd.

const D = preload("res://gdnc/circular_static_init_d.notest.gd")
const B = preload("res://gdnc/circular_static_init_b.notest.gd")
const C = preload("res://gdnc/circular_static_init_c.notest.gd")
const E = preload("res://gdnc/circular_static_init_e.notest.gd")

const LIMIT_A = 1

static var any_a = note_a("any", [B.show_b()])
static var list_a: Array = [note_a("list", B.show_b())]
static var map_a: Dictionary = {"a": LIMIT_A}
static var typed_a: Dictionary[String, int] = {"a": LIMIT_A}
static var bytes_a: PackedByteArray = [1, 2]
static var count_a: int = LIMIT_A


static func note_a(what: String, value: Variant) -> Variant:
	print("a.", what, " = ", value)
	return value


static func show_a() -> String:
	return str(any_a, list_a, map_a, typed_a, bytes_a, count_a, InnerA.made_a)


class InnerA:
	static var made_a = say_a(LIMIT_A * 2)

	static func say_a(value: int) -> int:
		print("a.inner made = ", value)
		return value
