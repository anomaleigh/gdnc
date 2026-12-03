# Script.reload() in an exported game: refused while the script has
# instances (unless state is kept), and otherwise the static variables are
# initialised afresh, the inner classes' too, running _static_init() again
# even when state is kept (only the editor keeps it). Each reload compiles
# the script again, so the errors Godot prints compiling it are printed again.
const Helper = preload("res://gdnc/script_reload_helper.notest.gd")


func test():
	var script: Script = Helper
	print(Helper.count, " ", Helper.Inner.names)
	Helper.count = 9
	Helper.Inner.names.append("added")
	print(script.reload(true), " ", Helper.count, " ", Helper.Inner.names)
	Helper.count = 4
	var held = Helper.new()
	print(script.reload(false), " ", Helper.count)
	held = null
	print(script.reload(false), " ", Helper.count)
