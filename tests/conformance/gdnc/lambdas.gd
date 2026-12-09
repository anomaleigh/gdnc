# Lambdas and callables: captures copied at creation, lambdas
# using self, lambdas as signal handlers and array callbacks, nested and
# named lambdas, wrong argument counts, static functions as Callables, and a
# lambda whose owner was freed.
signal pinged(value: int)

var member := 5
var log_lines := []


static func twice(x: int) -> int:
	return x * 2


class Holder:
	var callback: Callable

	func make() -> Callable:
		return func(): return "from holder"


func test():
	var base := 10
	var add := func(x: int) -> int: return x + base + member
	base = 100 # Captured by value: the lambda still sees 10.
	print(add.call(1), " ", add.get_argument_count())
	print([1, 2, 3].map(func(v): return v * base), " ", [3, 1, 2].filter(func(v): return v > 1))
	pinged.connect(func(value): log_lines.append("pinged %d" % value))
	pinged.emit(7)
	print(log_lines)
	var outer := func(a):
		var inner := func(b): return a + b
		return inner.call(1)
	print(outer.call(41))
	var named := func double_it(x): return x * 2
	print(named.call(21))
	var t = twice
	var u := Callable(twice)
	print(t.call(4), " ", u.call(5), " ", t == u, " ", add == add, " ", add.is_valid())
	print(Holder.new().make().call())
	call_without_arguments(add)
	var holder := Node.new()
	var dangling := (func(): return holder).bind()
	holder.free()
	test_owner_kept_alive()
	print("end")


# A lambda using `self` keeps a reference-counted owner alive, as the
# interpreter's GDScriptLambdaSelfCallable does.
class Counter:
	var count := 0

	func incrementer() -> Callable:
		return func():
			count += 1
			return count


# The error ends only this function.
func call_without_arguments(p_callable: Callable) -> void:
	p_callable.call() # Runtime error: too few arguments.
	print("not reached")


func test_owner_kept_alive():
	var counter := Counter.new()
	var step := counter.incrementer()
	counter = null
	print(step.call(), " ", step.call(), " ", step.is_valid())
