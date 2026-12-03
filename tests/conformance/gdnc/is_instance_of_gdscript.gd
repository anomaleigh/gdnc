# is_instance_of(value, GDScript) for a script of the project: true, as `is`
# says, directly and through the function as a Callable.
class Inner:
	pass


func test():
	var script = [Inner][0]
	print(is_instance_of(script, GDScript), " ", is_instance_of(script, Script), " ", script is GDScript)
	var check := is_instance_of
	print(check.call(script, GDScript), " ", check.call(Inner.new(), GDScript))
