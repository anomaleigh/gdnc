# Says when a resource with it loads.
extends Resource

@export var title: String:
	set(value):
		title = value
		print("loaded ", value)
