# Engine classes used as values for the first time on two threads at once,
# from two scripts: the interpreter has one value per class
# (GDScriptLanguage's global array), so both threads get the same ones.
const A = preload("res://gdnc/native_class_value_threads_a.notest.gd")
const B = preload("res://gdnc/native_class_value_threads_b.notest.gd")

var arrived := 0
var arrived_lock := Mutex.new()


# Both threads start their classes together.
func meet() -> void:
	arrived_lock.lock()
	arrived += 1
	arrived_lock.unlock()
	while true:
		arrived_lock.lock()
		var both := arrived == 2
		arrived_lock.unlock()
		if both:
			return


func classes_a() -> Array:
	meet()
	return A.classes()


func classes_b() -> Array:
	meet()
	return B.classes()


func test():
	var first := Thread.new()
	var second := Thread.new()
	first.start(classes_a)
	second.start(classes_b)
	var a: Array = first.wait_to_finish()
	var b: Array = second.wait_to_finish()
	var same := 0
	for i in a.size():
		if is_same(a[i], b[i]):
			same += 1
	print(a.size(), " ", same)
