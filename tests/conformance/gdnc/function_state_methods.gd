# The state a coroutine returns while it waits shows as the interpreter's
# GDScriptFunctionState: its class, and its methods (no is_valid(), a
# Godot 3 method); its base named so in errors.
signal go


func waits():
	await go
	return 1


func test():
	var state = call("waits")
	print(state.get_class(), " ", state.is_class("GDScriptFunctionState"), " ", state.is_class("RefCounted"), " ", state.is_class("GDNCFunctionState"))
	print(state.has_method("is_valid"), " ", state.has_signal("completed"))
	call_is_valid(state)
	go.emit()
	print("end")


# The error ends only this function.
func call_is_valid(p_state) -> void:
	print(p_state.is_valid()) # Runtime error: no such method.
	print("not reached")
