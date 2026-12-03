# @rpc settings reach the multiplayer API through the script
# (Script.get_rpc_config()), as networked projects rely on; inherited ones
# included.
extends "res://gdnc/rpc_base.notest.gd"


@rpc("any_peer", "call_local", "reliable", 2)
func ping() -> void:
	pass


@rpc
func pong() -> void:
	pass


func test() -> void:
	var config: Dictionary = (get_script() as Script).get_rpc_config()
	# As Strings: StringNames sort by identity, not text.
	var names: Array[String] = []
	for method: StringName in config:
		names.append(String(method))
	names.sort()
	for method: String in names:
		var settings: Dictionary = config[StringName(method)]
		var keys: Array = settings.keys()
		keys.sort()
		var parts: PackedStringArray = []
		for key: String in keys:
			parts.append("%s=%s" % [key, settings[key]])
		print(method, " ", ", ".join(parts))
