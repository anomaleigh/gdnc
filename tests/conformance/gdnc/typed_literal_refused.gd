# A typed Array or Dictionary literal with an element the type refuses, as
# OPCODE_CONSTRUCT_TYPED_ARRAY and _DICTIONARY build it: typed first, then
# each element set, so a refused element leaves nil in its place (an Array
# keeps its size) and the engine reports the set that failed.
class Foo: pass
class Bar extends Foo: pass
class Baz extends Foo: pass


func test():
	var bars: Array[Bar] = [Bar.new() as Foo, Baz.new() as Foo, Bar.new() as Foo]
	print(bars.size(), " ", bars[1] == null, " ", bars[0] != null)
	var keyed: Dictionary[Bar, int] = { Bar.new() as Foo: 1, Baz.new() as Foo: 2 }
	print(keyed.size())
	var text = "not a number"
	var ints: Array[int] = [1, text, 3]
	print(ints)
