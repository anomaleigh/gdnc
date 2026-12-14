# Names an add-on's singleton: it does not load where the add-on is missing.
extends RefCounted


func present() -> bool:
	return GDNCTestAddonSingleton != null
