class_name FailedNamedItself
extends RefCounted


static func is_plugin(value) -> bool:
	return value is EditorPlugin


static func make() -> FailedNamedItself:
	return FailedNamedItself.new()
