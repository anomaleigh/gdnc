# A resource that says when it loads.
extends Resource

@export var label := "":
	set(value):
		label = value
		print(value, " loaded")
