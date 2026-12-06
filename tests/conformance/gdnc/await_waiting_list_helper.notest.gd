extends Node
# Used by await_waiting_list.gd.


func wait_for(p_source: Object, p_label: String, p_which: int) -> void:
	print("waiting ", p_label)
	var value = await _signal_of(p_source, p_which)
	print("resumed ", p_label, " with ", value)
	if p_which == 2:
		value = await _signal_of(p_source, 2)
		print("resumed ", p_label, " again with ", value)
		value = await _signal_of(p_source, 2)
		print("resumed ", p_label, " a third time with ", value)


func _signal_of(p_source: Object, p_which: int) -> Signal:
	return [p_source.first, p_source.second, p_source.third][p_which - 1]
