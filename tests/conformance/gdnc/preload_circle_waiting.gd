# A script waits for one it uses, which preloads a resource with the waiting
# script: the resource loads then, before the static variables of the script
# that preloads it are set.
const Stats = preload("res://gdnc/preload_circle_waiting_stats.notest.gd")
# Its helpers: preload_circle_waiting_stats.notest.gd, preload_circle_waiting_shop.notest.gd.


func test():
	print("test starts")
	print(Stats.new().shop())
