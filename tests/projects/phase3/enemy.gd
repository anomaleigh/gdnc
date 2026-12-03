# Extends Actor: its override is reached from Actor.greet(), and calls the
# base version through super.
class_name Enemy
extends Actor


func line() -> String:
	return "grr (" + super.line() + ")"
