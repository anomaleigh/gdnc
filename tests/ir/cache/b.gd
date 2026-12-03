# Uses class A by its global name.
extends RefCounted


func g() -> int:
	return A.f() + A.X
