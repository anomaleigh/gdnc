# Each instance holds one reference to its script, kept while it lives:
# the script outlives every other reference and goes with its last
# instance. Instances of inner classes and many short-lived ones too.
const PATH = "res://gdnc/instance_script_refs_helper.notest.gd"

class Inner:
	var items: Array = [1, 2]


func test():
	var script: Script = load(PATH)
	var before := script.get_reference_count()
	var a = script.new()
	var b = script.new()
	print(script.get_reference_count() - before)
	a = null
	print(script.get_reference_count() - before)
	b = null
	print(script.get_reference_count() - before)
	var kept = script.new()
	script = null
	print(kept.get_script().resource_path, " ", kept.value)
	var weak: WeakRef = weakref(kept.get_script())
	kept = null
	print(weak.get_ref() == null)
	print(load(PATH).new().value)
	var total := 0
	for i in 1000:
		var inner := Inner.new()
		total += inner.items.size()
	print(total)
