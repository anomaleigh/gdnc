# Runs for 30 frames, adding up squares (adder.gd). tools/debugger_check.py
# reads the lines below by number, so keep them where they are.
extends "res://adder.gd"

const LABEL := "main"

var frames := 0
var total := 0


func _ready() -> void:
	var stack := get_stack()
	print(stack[0]["function"], " ", stack[0]["line"], " ", stack.size())
	print_stack()
	# A script for another engine class: refused, with a stop in the
	# debugger that cannot continue.
	var node := Node.new()
	node.set_script(load("res://sprite_only.gd"))
	node.free()
	# A breakpoint statement: a stop that can continue.
	breakpoint


func _process(_delta: float) -> void:
	frames += 1
	total = add_up(frames)
	plain_sum(frames + 2)
	release_sum(frames)
	shown_sum(frames)
	scoped_sum(3)
	if frames == limit:
		print("total ", total)
		get_tree().quit()
