# An inner class's enum as a type, in every place one can be written.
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
static var s: Box.Kind
static var si: Box.Kind = Box.Kind.Y
var m: Box.Kind
var mi: Box.Kind = Box.Kind.Y
signal sg(a: Box.Kind)
var p: Box.Kind:
	get: return m
	set(x): m = x
func par(a: Box.Kind, b: Box.Kind = Box.Kind.Y) -> Box.Kind: return a if a else b
static func sta(a: Box.Kind) -> Array: return [a, a is Box.Kind]
func rest(a: Box.Kind, ...r: Array) -> int: return r.size()
signal tick
func co(a: Box.Kind) -> Box.Kind:
	tick.emit.call_deferred()
	await tick
	return a
func go(raw):
	var l: Box.Kind = raw
	var lam := func(q: Box.Kind, w := l) -> Box.Kind: return q
	var c = raw as Box.Kind
	p = raw
	s = c
	self.mi = p
	var five = 5
	var none = null
	var out := [l, lam.call(raw), c, p, s, si != null, mi, par(raw), par(l, raw), sta(raw), rest(l, 1, raw), await co(raw)]
	out.append([raw is Box.Kind, raw is not Box.Kind, five is Box.Kind, none is Box.Kind, lam.call(l) is Box.Kind])
	sg.connect(func(z: Box.Kind): out.append(z))
	sg.emit(l)
	for e: Box.Kind in [raw, l]: out.append(e)
	set("mi", raw)
	callv("par", [raw])
	var many: Array = [raw]
	match raw:
		var k when k is Box.Kind: out.append("when")
	return out
class In:
	static var s: Box.Kind
	static var si: Box.Kind = Box.Kind.Y
	var m: Box.Kind
	var mi: Box.Kind = Box.Kind.Y
	signal sg(a: Box.Kind)
	var p: Box.Kind:
		get: return m
		set(x): m = x
	func par(a: Box.Kind, b: Box.Kind = Box.Kind.Y) -> Box.Kind: return a if a else b
	static func sta(a: Box.Kind) -> Array: return [a, a is Box.Kind]
	func rest(a: Box.Kind, ...r: Array) -> int: return r.size()
	signal tick
	func co(a: Box.Kind) -> Box.Kind:
		tick.emit.call_deferred()
		await tick
		return a
	func go(raw):
		var l: Box.Kind = raw
		var lam := func(q: Box.Kind, w := l) -> Box.Kind: return q
		var c = raw as Box.Kind
		p = raw
		s = c
		self.mi = p
		var five = 5
		var none = null
		var out := [l, lam.call(raw), c, p, s, si != null, mi, par(raw), par(l, raw), sta(raw), rest(l, 1, raw), await co(raw)]
		out.append([raw is Box.Kind, raw is not Box.Kind, five is Box.Kind, none is Box.Kind, lam.call(l) is Box.Kind])
		sg.connect(func(z: Box.Kind): out.append(z))
		sg.emit(l)
		for e: Box.Kind in [raw, l]: out.append(e)
		set("mi", raw)
		callv("par", [raw])
		var many: Array = [raw]
		match raw:
			var k when k is Box.Kind: out.append("when")
		return out
class InKid extends In:
	func par(a: Box.Kind, b: Box.Kind = Box.Kind.Y) -> Box.Kind: return super(a, b)
class Far:
	class Mid:
		class End extends InKid:
			var again: Box.Kind = Box.Kind.Y
func test():
	for one in [self, In.new(), InKid.new(), Far.Mid.End.new()]:
		for x in await one.go(Box.Kind.Y): print(x)
	print("done")
