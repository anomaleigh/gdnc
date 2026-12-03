# Constants found in real projects that the emitter could not write before:
# infinities and NaN (INF, -INF, NAN, and values Godot folds to them, such
# as linear_to_db(0.0)); constant Arrays and Dictionaries holding preloaded
# resources, which cannot be embedded as bytes; and a variadic engine
# utility function held as a value.

const FIRST := preload("res://gdnc/constant_resource_first.tres")
const RESOURCES := [preload("res://gdnc/constant_resource_first.tres"), preload("res://gdnc/constant_resource_second.tres")]
const TYPED: Dictionary[String, Resource] = {
	"a": preload("res://gdnc/constant_resource_first.tres"),
	"b": preload("res://gdnc/constant_resource_second.tres"),
}
const NESTED := [[preload("res://gdnc/constant_resource_first.tres")], {"x": preload("res://gdnc/constant_resource_second.tres")}]


func nearest(values: Array[float]) -> float:
	var best := INF
	for value in values:
		best = minf(best, value)
	return best


func test() -> void:
	var near := INF
	var far := -INF
	var not_a_number := NAN
	print(near, " ", far, " ", is_nan(not_a_number), " ", linear_to_db(0.0))
	print(var_to_bytes(near).hex_encode(), " ", var_to_bytes(far).hex_encode())
	print(nearest([3.0, 1.5]), " ", nearest([]))

	for resource: Resource in RESOURCES:
		print(resource.resource_name)
	print(RESOURCES.size(), " ", RESOURCES.is_read_only(), " ", RESOURCES[0] == FIRST)
	print(TYPED.is_typed(), " ", TYPED.get_typed_key_builtin(), " ", TYPED.get_typed_value_class_name(), " ", TYPED.is_read_only())
	for key: String in TYPED:
		print(key, " ", TYPED[key].resource_name)
	print(NESTED[0][0].resource_name, " ", NESTED[1]["x"].resource_name, " ", NESTED[0].is_read_only())

	var say := print.bind("bound")
	say.call()
	say.call("first")
	# (Not get_method(): GDExtension's custom callables cannot report one;
	# see runtime/features/lambda_get_method.gd in the baseline.)
	print(say.is_valid())
	var out := print
	out.call("a", 1, true)
	print(out == print, " ", str(out))
