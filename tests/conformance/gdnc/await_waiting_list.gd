# Several coroutines of one instance waiting at once, resumed in any order
# and waiting again, then the instance freed: each instance lists its
# waiting coroutines (gdnc::InstanceHeader::waiting, linked through their
# frames), and freeing it clears exactly those still waiting, as GDScript
# clears its pending function states.
signal first
signal second
signal third

const Waiter = preload("res://gdnc/await_waiting_list_helper.notest.gd")


func test():
	var waiter := Node.new()
	waiter.set_script(Waiter)
	var other := Node.new()
	other.set_script(Waiter)
	waiter.wait_for(self, "a", 1)
	waiter.wait_for(self, "b", 2)
	waiter.wait_for(self, "c", 3)
	other.wait_for(self, "d", 2)
	second.emit(20)  # b and d: the middle of waiter's list and other's only one
	first.emit(10)  # a: now the head
	second.emit(21)  # b again (it waits twice), d again
	print("connections: ", first.get_connections().size(), " ", second.get_connections().size(), " ", third.get_connections().size())
	waiter.free()  # c is still waiting, and b for the third time
	third.emit(30)
	second.emit(22)
	print("connections after free: ", first.get_connections().size(), " ", second.get_connections().size(), " ", third.get_connections().size())
	other.free()
	second.emit(23)
	print("connections at the end: ", second.get_connections().size())
