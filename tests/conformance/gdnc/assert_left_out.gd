# Release builds leave out assert() with what it calls: its condition and its
# message. Debug builds run both the condition and, as Godot does, the message.
var calls := 0
var log := []

signal go


func test():
	plain()
	message()
	joined()
	in_loop()
	in_branches(3)
	with_lambda()
	member_written()
	locals_after([1, 2, 3])
	print("static ", counted_static())
	waits()
	for i in 4:
		print("go ", i)
		go.emit()
	print("before failing")
	failing()
	failing_with_message()
	failing_call(null)
	print("calls ", calls, " ", log)


func say(what: String, answer := true) -> bool:
	calls += 1
	log.append(what)
	print("ran ", what)
	return answer


func plain():
	assert(say("plain"))
	print("after plain")


func message():
	assert(say("condition"), str("text ", say("message")))
	print("after message")


func joined():
	assert(say("left") and say("right"))
	assert(say("first") or say("never"))
	assert(say("choice") if calls >= 0 else say("other"))
	print("after joined")


func in_loop():
	var total := 0
	for i in 3:
		assert(say("loop %d" % i))
		total += i
	while total > 1:
		total -= 1
		assert(say("while"))
	print("total ", total)


func in_branches(value: int):
	if value > 2:
		assert(say("branch"))
	else:
		print("not here")
	match value:
		3:
			assert(say("match"))
		_:
			print("nor here")


func with_lambda():
	var held := []
	assert((func(): held.append(1); return held.size() == 1).call())
	print("held ", held)


var count := 0


func add() -> int:
	count += 1
	return count


func member_written():
	assert(add() == 1)
	print("count ", count)
	count += 1
	assert(add() > 1)
	print("count ", count)


func locals_after(list: Array):
	var last = null
	assert(list.pop_back() == 3)
	last = list[-1]
	var size := list.size()
	assert(size == list.size() and say("size"))
	print(last, " ", size, " ", list)


static var made := 0


static func make() -> int:
	made += 1
	return made


static func counted_static() -> int:
	assert(make() == 1)
	return made


func waits():
	print(await later("before"))
	assert(await later("awaited"))
	print("after await")
	print(await later("after"))


func later(what: String) -> bool:
	await go
	return say(what)


func failing():
	assert(say("failing", false))
	print("goes on")


func failing_with_message():
	assert(say("failing again", false), "message")
	print("goes on again")


func failing_call(object):
	assert(object.missing())
	print("goes on after a call on null")
