# The first suspension copies the stack frame. Subsequent caller writes
# must detach from the packed data that the suspended frame holds.
signal resume_read


func read_buffer(data: PackedInt32Array, wait: bool) -> int:
	if wait:
		await resume_read
	print(data[0])
	return data[0]


func test() -> void:
	var data := PackedInt32Array([42])
	print(await read_buffer(data, false))
	read_buffer(data, true)
	data[0] = 10
	resume_read.emit()
	print(data)
