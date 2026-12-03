# What compiled code reports about compiled scripts and the callables GDNC
# makes, compared with the interpreter: get_class()/is_class() on a script
# (typed and untyped), and the text and get_method() of lambdas, static
# functions and utility functions held as values.
func test():
	var script: Script = StaticHelper
	var untyped: Variant = load("res://gdnc/static_helper.notest.gd")
	print(script.get_class(), " ", untyped.get_class())
	print(script.is_class("GDScript"), " ", script.is_class("Script"), " ", untyped.is_class(&"Resource"), " ", script.is_class("Node"))

	var named := func doubled(x): return x * 2
	var anonymous := func(x): return x + 1
	print(named, " ", anonymous)
	print(named.get_method(), " ", anonymous.get_method())
	var untyped_named = named
	print(untyped_named.get_method())

	var static_fn: Callable = StaticHelper.twice
	print(static_fn, " ", static_fn.get_method(), " ", static_fn.call(5))
	var printer: Callable = print
	print(printer, " ", printer.get_method())
	# Engine callables answer for themselves.
	print(Callable(self, "test").get_method())
