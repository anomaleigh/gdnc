# Names on a script that are not its own (no constant, static variable,
# inner class or static function of that name): the Script resource's
# properties, read and written as GDScript::_get() and _set() leave them to
# Object. (source_code is left out: compiled scripts ship without source.)
const Helper: GDScript = preload("res://gdnc/script_object_properties_helper.notest.gd") # Typed as the resource (as gdUnit4 writes it): a plain constant would only offer the script's own names.


func test():
	print(Helper.resource_path, " ", Helper.count)
	var script: GDScript = Helper # A constant's properties cannot be assigned.
	script.resource_name = "named"
	script.count = 5
	print(Helper.resource_name, " ", Helper.count, " ", Helper.resource_local_to_scene)
