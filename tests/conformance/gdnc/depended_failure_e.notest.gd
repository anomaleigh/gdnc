# Depends on a script that failed to load as a dependency, loaded before it.
extends RefCounted

const Dependent = preload("res://gdnc/depended_failure_b.notest.gd")

static var count := 6
