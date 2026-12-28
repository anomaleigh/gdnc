# A resource that says when it loads.
extends Resource

@export var size := 1:
	set(value):
		size = value
		print("look loaded")
