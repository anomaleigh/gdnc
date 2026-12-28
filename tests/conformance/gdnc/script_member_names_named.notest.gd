extends Node

const resource_path = "own path"
const source_code = "own source"
const own = "own"
static var resource_name = "own name"
static var resource_local_to_scene = "own local"
static var reload = 1
static var plain = 2


static func changed() -> String:
	return "own changed"


static func get_path_text() -> String:
	return resource_path


static func helper() -> String:
	return "help"


static func show() -> void:
	print(resource_path, " ", source_code, " ", resource_name, " ", resource_local_to_scene, " ", reload, " ", plain, " ", changed(), " ", get_path_text())
