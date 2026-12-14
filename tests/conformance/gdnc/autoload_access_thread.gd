# The conformance project's autoload (autoload_access.gd) read first on
# another thread.


func test():
	var thread := Thread.new()
	thread.start(func(): return FeatureAutoload.counter)
	print(thread.wait_to_finish())
