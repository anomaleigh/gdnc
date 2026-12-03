# Helper for rpc_config.gd: a base class with an @rpc function.
extends Node


@rpc("authority", "call_remote", "unreliable_ordered")
func from_base() -> void:
	pass
