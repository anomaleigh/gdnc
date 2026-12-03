# A script whose extension is in capitals: Godot loads it as GDScript (its
# loader lowercases the extension), so it is compiled and served as any.
const Helper = preload("res://gdnc/script_extension_case_helper.notest.GD")


func test():
	print(Helper.new().name_of(), " ", load("res://gdnc/script_extension_case_helper.notest.GD") == Helper)
