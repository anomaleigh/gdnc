# `self` read as a value: one Variant per run of the function, as the
# interpreter's stack[ADDR_STACK_SELF], holding no reference of its own.
# Reference counts while `self` is compared, held and listed; `self` after
# its last other reference goes; in a coroutine across an await, in a
# lambda, and a node's.
class Counted:
	var log: Array = []

	func counts() -> String:
		var before := get_reference_count()
		var same := self == self
		var after_compare := get_reference_count()
		var me = self
		var with_local := get_reference_count()
		me = null
		var list := [self, self]
		var with_list := get_reference_count()
		list.clear()
		return "%s %s %s %s %s %s" % [before, same, after_compare, with_local, with_list, get_reference_count()]

	func drop_and_read(holder: Array) -> String:
		holder.clear()
		var me = self
		return "%s %s %s" % [self == me, is_instance_valid(self), get_reference_count()]

	func waits(source: Signal) -> void:
		log.append(self == self)
		await source
		log.append([self == self, get_reference_count()])

	func in_lambda() -> String:
		var check := func(): return [self == self, get_reference_count()]
		return str(check.call())


signal ping


func test():
	var counted := Counted.new()
	print("counts ", counted.counts())
	print("lambda ", counted.in_lambda())
	print("dropped ", Counted.new().drop_and_read([]))
	var holder := [Counted.new()]
	print("last reference ", holder[0].drop_and_read(holder))

	var waiting := Counted.new()
	var untyped = waiting
	untyped.waits(ping)
	ping.emit()
	print("after await ", waiting.log)

	var node := Node.new()
	var child := Node.new()
	node.add_child(child)
	print("node ", child.get_parent() == node, " ", node == child, " ", self == self, " ", [self].has(self))
	node.free()
