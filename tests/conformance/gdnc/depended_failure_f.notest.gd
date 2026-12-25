# Depends on a script that sets its static variables, then on one that does
# not load in an exported game.
extends RefCounted

const Setter = preload("res://gdnc/depended_failure_g.notest.gd")
const Failing = preload("res://gdnc/depended_failure_h.notest.gd")

static var count := 7
static var names: Array[String] = ["own"]
static var table: Dictionary = {"own": 1}
