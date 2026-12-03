# A valid script compiled right after broken.gd, to prove that a failed
# compile leaves no recorder state behind.
extends RefCounted


func double(value: int) -> int:
	return value * 2
