# Calling a lambda as the interpreter's lambda callables do: a captured
# object freed since is passed as null, with an engine error; a lambda using
# `self` whose object lost its script reports an invalid instance.
class Holder:
	var value := 5

	func make() -> Callable:
		return func(): return value


func test():
	var node := Node.new()
	var show_captured := func(): return node
	node.free()
	print(show_captured.call())
	var holder := Holder.new()
	var reads_self := holder.make()
	print(reads_self.call())
	holder.set_script(null)
	call_lambda(reads_self)
	print("end")


# The error ends only this function.
func call_lambda(p_lambda: Callable) -> void:
	print(p_lambda.call()) # Runtime error: its object lost its script.
	print("not reached")
