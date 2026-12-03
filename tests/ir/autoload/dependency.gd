# Refers to the Settings autoload, so it only compiles when autoload globals exist.
extends RefCounted


static func volume() -> int:
	return Settings.volume
