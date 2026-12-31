# A class inside another file's inner class as a type, in every place one can be written.
# Helper: type_places_other.notest.gd.
const Other = preload("res://gdnc/type_places_other.notest.gd")
const Al = Box.Low
enum Mode { A, B = 7 }
class Local:
	var v := 1
	func _to_string(): return "Local"
class LocalKid extends Local:
	func _to_string(): return "LocalKid"
class Box:
	enum Kind { X, Y = 4 }
	class Low:
		func _to_string(): return "Low"
static var s: Other.Deep.Deeper
static var si: Other.Deep.Deeper = Other.Deep.Deeper.new()
var m: Other.Deep.Deeper
var mi: Other.Deep.Deeper = Other.Deep.Deeper.new()
signal sg(a: Other.Deep.Deeper)
var p: Other.Deep.Deeper:
	get: return m
	set(x): m = x
func par(a: Other.Deep.Deeper, b: Other.Deep.Deeper = Other.Deep.Deeper.new()) -> Other.Deep.Deeper: return b if a == null else a
static func sta(a: Other.Deep.Deeper) -> Array: return [a, a is Other.Deep.Deeper]
func rest(a: Other.Deep.Deeper, ...r: Array) -> int: return r.size()
signal tick
func co(a: Other.Deep.Deeper) -> Other.Deep.Deeper:
	tick.emit.call_deferred()
	await tick
	return a
func go(raw):
	var l: Other.Deep.Deeper = raw
	var lam := func(q: Other.Deep.Deeper, w := l) -> Other.Deep.Deeper: return q
	var c = raw as Other.Deep.Deeper
	p = raw
	s = c
	self.mi = p
	var five = 5
	var none = null
	var out := [l, lam.call(raw), c, p, s, si != null, mi, par(raw), par(l, raw), sta(raw), rest(l, 1, raw), await co(raw)]
	out.append([raw is Other.Deep.Deeper, raw is not Other.Deep.Deeper, five is Other.Deep.Deeper, none is Other.Deep.Deeper, lam.call(l) is Other.Deep.Deeper])
	sg.connect(func(z: Other.Deep.Deeper): out.append(z))
	sg.emit(l)
	for e: Other.Deep.Deeper in [raw, l]: out.append(e)
	set("mi", raw)
	callv("par", [raw])
	var many: Array = [raw]
	match raw:
		var k when k is Other.Deep.Deeper: out.append("when")
	return out
class In:
	static var s: Other.Deep.Deeper
	static var si: Other.Deep.Deeper = Other.Deep.Deeper.new()
	var m: Other.Deep.Deeper
	var mi: Other.Deep.Deeper = Other.Deep.Deeper.new()
	signal sg(a: Other.Deep.Deeper)
	var p: Other.Deep.Deeper:
		get: return m
		set(x): m = x
	func par(a: Other.Deep.Deeper, b: Other.Deep.Deeper = Other.Deep.Deeper.new()) -> Other.Deep.Deeper: return b if a == null else a
	static func sta(a: Other.Deep.Deeper) -> Array: return [a, a is Other.Deep.Deeper]
	func rest(a: Other.Deep.Deeper, ...r: Array) -> int: return r.size()
	signal tick
	func co(a: Other.Deep.Deeper) -> Other.Deep.Deeper:
		tick.emit.call_deferred()
		await tick
		return a
	func go(raw):
		var l: Other.Deep.Deeper = raw
		var lam := func(q: Other.Deep.Deeper, w := l) -> Other.Deep.Deeper: return q
		var c = raw as Other.Deep.Deeper
		p = raw
		s = c
		self.mi = p
		var five = 5
		var none = null
		var out := [l, lam.call(raw), c, p, s, si != null, mi, par(raw), par(l, raw), sta(raw), rest(l, 1, raw), await co(raw)]
		out.append([raw is Other.Deep.Deeper, raw is not Other.Deep.Deeper, five is Other.Deep.Deeper, none is Other.Deep.Deeper, lam.call(l) is Other.Deep.Deeper])
		sg.connect(func(z: Other.Deep.Deeper): out.append(z))
		sg.emit(l)
		for e: Other.Deep.Deeper in [raw, l]: out.append(e)
		set("mi", raw)
		callv("par", [raw])
		var many: Array = [raw]
		match raw:
			var k when k is Other.Deep.Deeper: out.append("when")
		return out
class InKid extends In:
	func par(a: Other.Deep.Deeper, b: Other.Deep.Deeper = Other.Deep.Deeper.new()) -> Other.Deep.Deeper: return super(a, b)
class Far:
	class Mid:
		class End extends InKid:
			var again: Other.Deep.Deeper = Other.Deep.Deeper.new()
func test():
	for one in [self, In.new(), InKid.new(), Far.Mid.End.new()]:
		for x in await one.go(Other.Deep.Deeper.new()): print(x)
	print("done")
