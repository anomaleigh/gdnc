# A script whose static initialiser calls another that holds it as a constant:
# the constant is the script being loaded, then and later.


func test():
	var script: Script = load("res://gdnc/own_script_static_b.notest.gd")
	print(script.value)
	print(script.A.seen(), " ", script.A.B == script, " ", script.A.LISTED[0] == script)
