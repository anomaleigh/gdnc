# An Array of an inner class as a type, in every place one can be written.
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
static var s: Array[Local]
static var si: Array[Local] = [Local.new()] as Array[Local]
var m: Array[Local]
var mi: Array[Local] = [Local.new()] as Array[Local]
signal sg(a: Array[Local])
var p: Array[Local]:
	get: return m
	set(x): m = x
func par(a: Array[Local], b: Array[Local] = [Local.new()] as Array[Local]) -> Array[Local]: return a if a else b
static func sta(a: Array[Local]) -> Array: return [a, a is Array[Local]]
func rest(a: Array[Local], ...r: Array) -> int: return r.size()
signal tick
func co(a: Array[Local]) -> Array[Local]:
	tick.emit.call_deferred()
	await tick
	return a
func go(raw):
	var l: Array[Local] = raw
	var lam := func(q: Array[Local], w := l) -> Array[Local]: return q
	var c = raw as Array[Local]
	p = raw
	s = c
	self.mi = p
	var five = 5
	var none = null
	var out := [l, lam.call(raw), c, p, s, si != null, mi, par(raw), par(l, raw), sta(raw), rest(l, 1, raw), await co(raw)]
	out.append([raw is Array[Local], raw is not Array[Local], five is Array[Local], none is Array[Local], lam.call(l) is Array[Local]])
	sg.connect(func(z: Array[Local]): out.append(z))
	sg.emit(l)
	for e: Array[Local] in [raw, l]: out.append(e)
	set("mi", raw)
	callv("par", [raw])
	var many: Array = [raw]
	match raw:
		var k when k is Array[Local]: out.append("when")
	return out
class In:
	static var s: Array[Local]
	static var si: Array[Local] = [Local.new()] as Array[Local]
	var m: Array[Local]
	var mi: Array[Local] = [Local.new()] as Array[Local]
	signal sg(a: Array[Local])
	var p: Array[Local]:
		get: return m
		set(x): m = x
	func par(a: Array[Local], b: Array[Local] = [Local.new()] as Array[Local]) -> Array[Local]: return a if a else b
	static func sta(a: Array[Local]) -> Array: return [a, a is Array[Local]]
	func rest(a: Array[Local], ...r: Array) -> int: return r.size()
	signal tick
	func co(a: Array[Local]) -> Array[Local]:
		tick.emit.call_deferred()
		await tick
		return a
	func go(raw):
		var l: Array[Local] = raw
		var lam := func(q: Array[Local], w := l) -> Array[Local]: return q
		var c = raw as Array[Local]
		p = raw
		s = c
		self.mi = p
		var five = 5
		var none = null
		var out := [l, lam.call(raw), c, p, s, si != null, mi, par(raw), par(l, raw), sta(raw), rest(l, 1, raw), await co(raw)]
		out.append([raw is Array[Local], raw is not Array[Local], five is Array[Local], none is Array[Local], lam.call(l) is Array[Local]])
		sg.connect(func(z: Array[Local]): out.append(z))
		sg.emit(l)
		for e: Array[Local] in [raw, l]: out.append(e)
		set("mi", raw)
		callv("par", [raw])
		var many: Array = [raw]
		match raw:
			var k when k is Array[Local]: out.append("when")
		return out
class InKid extends In:
	func par(a: Array[Local], b: Array[Local] = [Local.new()] as Array[Local]) -> Array[Local]: return super(a, b)
class Far:
	class Mid:
		class End extends InKid:
			var again: Array[Local] = [Local.new()] as Array[Local]
func test():
	for one in [self, In.new(), InKid.new(), Far.Mid.End.new()]:
		for x in await one.go([Local.new()] as Array[Local]): print(x)
	print("done")
