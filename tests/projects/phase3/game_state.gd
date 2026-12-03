# Autoload: the score, with a setter that announces changes, and a static
# log every other script can append to.
extends Node

signal score_changed(score: int)

const MAX_SCORE = 100

static var log_lines: Array[String] = []

var score := 0:
	set(value):
		score = mini(value, MAX_SCORE)
		score_changed.emit(score)


static func note(text: String) -> void:
	log_lines.append(text)


func _notification(what: int) -> void:
	if what == NOTIFICATION_READY:
		print("GameState ready")
