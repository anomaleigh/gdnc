extends Node
# Used by await_instance_freed.gd.


func wait_for(p_source: Object, p_label: String) -> void:
	print("waiting ", p_label)
	await p_source.go
	print("resumed ", p_label) # Never: the instance is freed first.
