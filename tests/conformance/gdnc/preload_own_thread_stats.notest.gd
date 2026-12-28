extends Resource

const BASE = preload("res://gdnc/preload_own_thread_stats.notest.tres")

var reads := 0
@export var power := 1:
	set(value):
		power = value
		if BASE == null or BASE is Resource:
			reads += 1
