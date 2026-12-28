extends Resource

const Shop = preload("res://gdnc/preload_circle_waiting_shop.notest.gd")
static var made := said()
@export var power := 1:
	set(value):
		power = value
		print("power set ", value)


static func said() -> int:
	print("stats static")
	return 1


func shop() -> int:
	return Shop.price + Shop.power()
