# Helper for script_typed_elements.gd: a base class with a member typed with
# another project script.
extends RefCounted

const Helper = preload("res://gdnc/element_type_helper.notest.gd")

var by_helper: Dictionary[Helper, String] = {}
