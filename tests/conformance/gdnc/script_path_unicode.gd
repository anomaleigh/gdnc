# A script whose file name is not ASCII: found by its path, through
# preload(), load() and ResourceLoader, as any other.
const Helper = preload("res://gdnc/script_path_ünïcödé.notest.gd")


func test():
	var script: Script = Helper
	print(Helper.new().greet(), " ", script.resource_path.get_file())
	var loaded: Script = load("res://gdnc/script_path_ünïcödé.notest.gd")
	print(loaded == Helper, " ", ResourceLoader.exists("res://gdnc/script_path_ünïcödé.notest.gd"), " ", loaded.new().greet())
