# A script whose dependency does not load in an exported game (it names an
# editor-only class) fails to load too, with "Failed to compile depended
# scripts", as do the scripts that load it as their own dependency. Each
# still runs, but its static variables keep their types' empty values. A
# script loaded later that depends on one of them finds it loaded; one that
# depends on the failing script itself loads that again, and fails. What a
# dependency that did load wrote to its static variables stays.
func test():
	var c = load("res://gdnc/depended_failure_c.notest.gd")
	print(c.can_instantiate())
	print(c.mark_of())
	var b = load("res://gdnc/depended_failure_b.notest.gd")
	print(b.can_instantiate())
	print(b.describe())
	print(b.new().value())
	var d = load("res://gdnc/depended_failure_d.notest.gd")
	print(d.count)
	var e = load("res://gdnc/depended_failure_e.notest.gd")
	print(e.count)
	var f = load("res://gdnc/depended_failure_f.notest.gd")
	print(f.count, " ", f.names, " ", f.table)
