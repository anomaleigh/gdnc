# An autoload reached by name (op store_global in the IR), as
# tests/conformance's project registers it (tools/conformance.py,
# make_project()).


func test():
	print(FeatureAutoload.name, " ", FeatureAutoload.counter)
	FeatureAutoload.bump(2)
	print(FeatureAutoload.counter, " ", FeatureAutoload.describe())
	var untyped = FeatureAutoload
	untyped.bump(3)
	print(untyped.counter)
