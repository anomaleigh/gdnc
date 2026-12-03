# A coroutine waiting at an await when its script instance is freed: the
# object's script replaced (as an inherited scene that overrides the script
# does while instancing), or the object freed. As GDScript clears the
# waiting function (GDScriptInstance's destructor), it never resumes and
# nothing is reported; the signal stays usable.
signal go

const Waiter = preload("res://gdnc/await_instance_freed_helper.notest.gd")


func test():
	var replaced := Node.new()
	replaced.set_script(Waiter)
	replaced.wait_for(self, "replaced")
	replaced.set_script(null)
	var freed := Node.new()
	freed.set_script(Waiter)
	freed.wait_for(self, "freed")
	freed.free()
	var kept := Node.new()
	kept.set_script(Waiter)
	kept.wait_for(self, "kept")
	go.emit()
	print("connections left: ", go.get_connections().size())
	replaced.free()
	kept.free()
