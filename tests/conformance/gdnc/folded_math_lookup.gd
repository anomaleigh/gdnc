# The constants of folded_math_constants.gd whose value depends on the
# machine, looked up by name at run time: from the script's constant map,
# which compiled code fills on the device too.
const Folded = preload("folded_math_constants.gd")


func test() -> void:
	var script: Variant = Folded
	print(Folded.bytes(script.TAN_30), " ", Folded.bytes(script.get_script_constant_map()["DOUBLED"]), " ", script.POWER)
	print(Folded.bytes(script.get_script_constant_map()["Kind"]), " ", Folded.bytes(script.get_script_constant_map()["NOT_A_NUMBER"]))
	var helper: Variant = load("res://gdnc/folded_math_helper.notest.gd")
	print(Folded.bytes(helper.TAN_30), " ", helper.POWER, " ", Folded.bytes(helper.Size))
	for property in Folded.new().get_property_list():
		if property["name"] == "hinted":
			print(property["hint_string"])
