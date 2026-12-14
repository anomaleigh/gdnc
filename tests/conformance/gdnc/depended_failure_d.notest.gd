# Depends directly on a script that does not load in an exported game.
extends RefCounted

const Failing = preload("res://gdnc/depended_failure_a.notest.gd")

static var count := 4
