# Reads own_script_static_b.notest.gd's script while that script's static
# variables are initialised (own_script_static.gd).
const B = preload("res://gdnc/own_script_static_b.notest.gd")
const LISTED := [B]


static func seen() -> Array:
	var script: Variant = B
	return [script != null, LISTED[0] == script, script.value]
