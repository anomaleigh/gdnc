# Loading a script loads what the scripts it uses preload, as GDScript's
# analyser does, and sets their static variables before their own scenes'
# resources are made, also where they name the script in turn.
# Uses preload_order_named_base.notest.gd, preload_order_named_base_by.notest.gd.
# Uses preload_order_named_used.notest.gd, preload_order_named_used_by.notest.gd.
# Uses preload_order_named_say.notest.gd.


func test():
	for name in ["base", "used"]:
		load("res://gdnc/preload_order_named_" + name + "_by.notest.gd")
		print(name, " loaded")
