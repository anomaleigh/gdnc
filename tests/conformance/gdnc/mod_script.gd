# A mod: a script made from text at run time, always interpreted, given the
# compiled game's scripts and objects. Its mistakes come last, one a function.
extends Node

signal hit(amount: int)
enum Kind { A, B = 5 }

class Item:
	extends RefCounted
	signal used(by: String)
	const LIMIT := 9
	static var made := 0
	var label := "item"
	var power: int = 2
	var typed: Array[int] = [1, 2]
	var guarded := 1:
		set(value): guarded = clampi(value, 0, 10)
		get: return guarded * 100
	func _init(l := "item") -> void: label = l; made += 1
	func use(times: int, by := "me") -> String: used.emit(by); return "%s x%d by %s" % [label, times, by]
	func fail() -> int: var d = null; return d.nothing
	func later() -> int:
		await Engine.get_main_loop().process_frame
		return power
	func twice_later(v):
		await Engine.get_main_loop().process_frame
		await Engine.get_main_loop().process_frame
		return [v, v]
	func at_once() -> int:
		if power < 0: await Engine.get_main_loop().process_frame
		return 7
	func waits_for(other): return await other.later()
	static func static_later(v: int) -> int:
		await Engine.get_main_loop().process_frame
		return v + 1
	func _to_string() -> String: return "<" + label + ">"
	static func twice(v: int) -> int: return v * 2
	func many(a, ...rest) -> int: return rest.size()

class Sword extends Item:
	func use(times: int, by := "me") -> String: return "slash " + super(times, by)

const MOD := """
extends RefCounted
var log := []
var held: Array
func run(item, item_class, sword_class, node):
	print(item, " ", item.label, " ", item.power, " ", item.guarded, " ", item.use(2), " ", item.use(1, "mod"))
	item.guarded = 50; item.power += 3; item["label"] = "changed"
	print(item.guarded, item.power, item["label"], item.get("power"), item.typed)
	print(item is RefCounted, item is Node, is_instance_of(item, item_class), is_instance_of(item, sword_class), item.get_script() == item_class)
	item.used.connect(func(by): log.append(by)); item.connect("used", _on_used); item.use(1, "sig"); print(log)
	item.used.disconnect(_on_used); item.use(1, "again"); print(log, item.used.get_connections().size(), item.has_signal("used"))
	var sword = sword_class.new("blade")
	print(sword, sword.use(3), is_instance_of(sword, item_class), sword_class.get_base_script() == item_class)
	print(item_class.twice(4), item_class.made, item_class.LIMIT, sword_class.twice(5), sword_class.made); item_class.made += 10; print(item_class.made)
	print(item.many(1), item.many(1, 2, 3), item.has_method("use"), item.has_method("nope"), "power" in item, "nope" in item)
	print(Callable(item, "use").call(7), item.use.call(8, "c"), item.use.bind("b").call(9), item.call("use", 1), item.callv("use", [2, "v"]))
	print(item.use.get_argument_count(), item.use.is_valid(), item.use.get_method(), item.use == item.use, [item.use].has(item.use))
	var list := Array([], TYPE_OBJECT, "RefCounted", item_class); list.append(item); list.append(sword); print(list.size(), list.get_typed_script() == item_class)
	item.typed.append(3); print(item.typed); item.typed = [4, 5] as Array[int]; print(item.typed)
	var copy = inst_to_dict(item) if false else {}; print(copy)
	print(node.has_signal("hit"), node.Kind, node.name != "")
	node.hit.connect(func(a): print("hit ", a)); node.hit.emit(5); node.emit_signal("hit", 6)
	print(item_class, " ", str(sword_class) == str(sword_class), " ", item_class is Script, item_class.has_signal("changed"), item_class.get_script())
	var got = await item.later(); print("awaited ", got)
	print(await item.twice_later("v"), await item.at_once(), await item_class.static_later(4), await sword.later())
	print(await item.call("later"), await item.later.call(), await Callable(item, "twice_later").bind(1).call(), await node.waiter.call(3))
	print(await item.waits_for(sword), await sword.waits_for(self))
	later_done(item); print("not waited for"); await item.twice_later(0)
	var by: String = await wait_used(item); print("signal ", by)
	return "done"
func _on_used(by): log.append("m:" + by)
func later(): return await other_later()
func other_later(): await Engine.get_main_loop().process_frame; return "mod's own"
func later_done(item): print("then ", await item.later())
func wait_used(item):
	(func(): item.use(1, "deferred")).call_deferred()
	return await item.used
func e0(item): var state = item.later(); print("no await: ", state is RefCounted, str(state).get_slice("#", 0))
func e1(item): item.nope()
func e2(item): item.nope = 1
func e3(item): print(item.nope)
func e4(item): item.use()
func e5(item): item.use("x")
func e6(item): item.use(1, "a", "b")
func e7(item): item.power = "text"
func e8(item): item.typed = ["a"]
func e9(item): item.fail()
func e10(item): var n: Node = item; print(n)
func e11(item): print(item + 1)
func e12(item): for x in item: print(x)
func e13(item): print(item[0])
func e14(item): item.get_script().nope()
func e15(item): item.get_script().new(1, 2, 3)
func e16(item): item.get_script().use(1)
func e17(item): var t: Array[Node] = [item]; print(t)
func e18(item): item.LIMIT = 3
func e19(item): var n: Node = item.get_script(); print(n)
func e20(item): print(item.get_script() + 1)
func e21(item): var l := Array([], TYPE_OBJECT, "RefCounted", item.get_script()); l.append(RefCounted.new()); print(l.size())
func e22(item): var l := Array([], TYPE_OBJECT, "Node", null); l.append(item); l.append(item.get_script()); print(l.size())
func e23(item): item.get_script().connect("nope", e1); item.get_script().emit_signal("nope2")
func e24(item): print(item as Node, item.get_script() as Node)
func e25(item): var c := item.get_script() as GDScript; print(c == item.get_script(), c.source_code.length() > 0 if false else "")
"""

var waiter := func(v): await get_tree().process_frame; return v * 3

func test():
	var script := GDScript.new()
	script.source_code = MOD
	print(script.reload())
	var mod = script.new()
	var item := Item.new("potion")
	print(await mod.run(item, Item, Sword, self))
	for i in range(26):
		print("e", i); mod.call("e%d" % i, item)
	print(Item.made)
