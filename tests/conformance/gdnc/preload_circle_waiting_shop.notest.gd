const Stats = preload("res://gdnc/preload_circle_waiting_stats.notest.gd")
const GOODS = preload("res://gdnc/preload_circle_waiting.notest.tres")
static var price := said()


static func said() -> int:
	print("shop static")
	return 5


static func power() -> int:
	return GOODS.power
