# A script that does not load in an exported game (it names an editor-only
# class) has loaded what it preloads by then, as GDScript's analyser finds
# both: the resource's script runs, and fails in turn if it names one too.
# One that extends an editor-only class fails before that. The resources'
# scripts: failed_script_preloads_says.notest.gd, failed_script_preloads_fails.notest.gd.
func test():
	print("body")
	print(load("res://gdnc/failed_script_preloads_body.notest.gd").can_instantiate())
	print("base")
	print(load("res://gdnc/failed_script_preloads_base.notest.gd").can_instantiate())
	print("dependent")
	print(load("res://gdnc/failed_script_preloads_dependent.notest.gd").can_instantiate())
	print("again")
	print(load("res://gdnc/failed_script_preloads_body.notest.gd").can_instantiate())
