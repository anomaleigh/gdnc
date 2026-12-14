# A node's property read and then set (`node.position += v`) after a
# `continue` in the same loop (issue #11): the jump to the loop's next
# step passes the compiled get/set pair, which must still compile.
extends Node


func test():
	var nodes: Array[Node3D] = [Node3D.new(), null, Node3D.new()]
	for index in nodes.size():
		var node := nodes[index]
		if node == null:
			continue
		node.position += Vector3.UP
	var i := 0
	while i < nodes.size():
		var node := nodes[i]
		i += 1
		if node == null:
			continue
		var rest := node.position
		node.position = rest + Vector3.UP * i
	for node in nodes:
		if node == null:
			continue
		print(node.position)
		node.free()
