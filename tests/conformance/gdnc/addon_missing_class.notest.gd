# Names an add-on's class: it does not load where the add-on is missing.
extends RefCounted


func answer() -> int:
	return GDNCTestAddon.ANSWER
