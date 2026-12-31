# A Dictionary of another file's enum and an inner class as a type, in every place one can be written.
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
static var s: Dictionary[Other.Mode, Box.Low]
static var si: Dictionary[Other.Mode, Box.Low] = {Other.Mode.B: Box.Low.new()} as Dictionary[Other.Mode, Box.Low]
var m: Dictionary[Other.Mode, Box.Low]
var mi: Dictionary[Other.Mode, Box.Low] = {Other.Mode.B: Box.Low.new()} as Dictionary[Other.Mode, Box.Low]
signal sg(a: Dictionary[Other.Mode, Box.Low])
var p: Dictionary[Other.Mode, Box.Low]:
	get: return m
	set(x): m = x
func par(a: Dictionary[Other.Mode, Box.Low], b: Dictionary[Other.Mode, Box.Low] = {Other.Mode.B: Box.Low.new()} as Dictionary[Other.Mode, Box.Low]) -> Dictionary[Other.Mode, Box.Low]: return a if a else b
static func sta(a: Dictionary[Other.Mode, Box.Low]) -> Array: return [a, a is Dictionary[Other.Mode, Box.Low]]
func rest(a: Dictionary[Other.Mode, Box.Low], ...r: Array) -> int: return r.size()
signal tick
func co(a: Dictionary[Other.Mode, Box.Low]) -> Dictionary[Other.Mode, Box.Low]:
	tick.emit.call_deferred()
	await tick
	return a
func go(raw):
	var l: Dictionary[Other.Mode, Box.Low] = raw
	var lam := func(q: Dictionary[Other.Mode, Box.Low], w := l) -> Dictionary[Other.Mode, Box.Low]: return q
	var c = raw as Dictionary[Other.Mode, Box.Low]
	p = raw
	s = c
	self.mi = p
	var five = 5
	var none = null
	var out := [l, lam.call(raw), c, p, s, si != null, mi, par(raw), par(l, raw), sta(raw), rest(l, 1, raw), await co(raw)]
	out.append([raw is Dictionary[Other.Mode, Box.Low], raw is not Dictionary[Other.Mode, Box.Low], five is Dictionary[Other.Mode, Box.Low], none is Dictionary[Other.Mode, Box.Low], lam.call(l) is Dictionary[Other.Mode, Box.Low]])
	sg.connect(func(z: Dictionary[Other.Mode, Box.Low]): out.append(z))
	sg.emit(l)
	for e: Dictionary[Other.Mode, Box.Low] in [raw, l]: out.append(e)
	set("mi", raw)
	callv("par", [raw])
	var many: Array = [raw]
	match raw:
		var k when k is Dictionary[Other.Mode, Box.Low]: out.append("when")
	return out
class In:
	static var s: Dictionary[Other.Mode, Box.Low]
	static var si: Dictionary[Other.Mode, Box.Low] = {Other.Mode.B: Box.Low.new()} as Dictionary[Other.Mode, Box.Low]
	var m: Dictionary[Other.Mode, Box.Low]
	var mi: Dictionary[Other.Mode, Box.Low] = {Other.Mode.B: Box.Low.new()} as Dictionary[Other.Mode, Box.Low]
	signal sg(a: Dictionary[Other.Mode, Box.Low])
	var p: Dictionary[Other.Mode, Box.Low]:
		get: return m
		set(x): m = x
	func par(a: Dictionary[Other.Mode, Box.Low], b: Dictionary[Other.Mode, Box.Low] = {Other.Mode.B: Box.Low.new()} as Dictionary[Other.Mode, Box.Low]) -> Dictionary[Other.Mode, Box.Low]: return a if a else b
	static func sta(a: Dictionary[Other.Mode, Box.Low]) -> Array: return [a, a is Dictionary[Other.Mode, Box.Low]]
	func rest(a: Dictionary[Other.Mode, Box.Low], ...r: Array) -> int: return r.size()
	signal tick
	func co(a: Dictionary[Other.Mode, Box.Low]) -> Dictionary[Other.Mode, Box.Low]:
		tick.emit.call_deferred()
		await tick
		return a
	func go(raw):
		var l: Dictionary[Other.Mode, Box.Low] = raw
		var lam := func(q: Dictionary[Other.Mode, Box.Low], w := l) -> Dictionary[Other.Mode, Box.Low]: return q
		var c = raw as Dictionary[Other.Mode, Box.Low]
		p = raw
		s = c
		self.mi = p
		var five = 5
		var none = null
		var out := [l, lam.call(raw), c, p, s, si != null, mi, par(raw), par(l, raw), sta(raw), rest(l, 1, raw), await co(raw)]
		out.append([raw is Dictionary[Other.Mode, Box.Low], raw is not Dictionary[Other.Mode, Box.Low], five is Dictionary[Other.Mode, Box.Low], none is Dictionary[Other.Mode, Box.Low], lam.call(l) is Dictionary[Other.Mode, Box.Low]])
		sg.connect(func(z: Dictionary[Other.Mode, Box.Low]): out.append(z))
		sg.emit(l)
		for e: Dictionary[Other.Mode, Box.Low] in [raw, l]: out.append(e)
		set("mi", raw)
		callv("par", [raw])
		var many: Array = [raw]
		match raw:
			var k when k is Dictionary[Other.Mode, Box.Low]: out.append("when")
		return out
class InKid extends In:
	func par(a: Dictionary[Other.Mode, Box.Low], b: Dictionary[Other.Mode, Box.Low] = {Other.Mode.B: Box.Low.new()} as Dictionary[Other.Mode, Box.Low]) -> Dictionary[Other.Mode, Box.Low]: return super(a, b)
class Far:
	class Mid:
		class End extends InKid:
			var again: Dictionary[Other.Mode, Box.Low] = {Other.Mode.B: Box.Low.new()} as Dictionary[Other.Mode, Box.Low]
func test():
	for one in [self, In.new(), InKid.new(), Far.Mid.End.new()]:
		for x in await one.go({Other.Mode.B: Box.Low.new()} as Dictionary[Other.Mode, Box.Low]): print(x)
	print("done")
