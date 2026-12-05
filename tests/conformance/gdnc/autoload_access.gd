# An autoload reached by name (op store_global in the IR), as
# tests/conformance's project registers it (tools/conformance.py,
# make_project()). Compiled code reads it in place (gdnc::global_slot()):
# the node itself, read again in a loop, and read first on another thread.


func test():
	print(FeatureAutoload.name, " ", FeatureAutoload.counter)
	FeatureAutoload.bump(2)
	print(FeatureAutoload.counter, " ", FeatureAutoload.describe())
	var untyped = FeatureAutoload
	untyped.bump(3)
	print(untyped.counter)
	var root := (Engine.get_main_loop() as SceneTree).root
	print(FeatureAutoload == root.get_node("FeatureAutoload"))
	var total := 0
	for i in 5:
		FeatureAutoload.bump(1)
		total += FeatureAutoload.counter
	print(total)
	var thread := Thread.new()
	thread.start(func(): return FeatureAutoload.counter)
	print(thread.wait_to_finish())
