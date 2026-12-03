# The conformance project's autoload (see autoload_access.gd).
extends Node

var counter := 1


func bump(by: int) -> void:
	counter += by


func describe() -> String:
	return "counter is %d" % counter
