# Helper for script_values.gd: a global class used as a type, instantiated
# and tested with `is`/`as` from another script.
class_name ValueHelper

var amount := 1


func doubled() -> int:
	return amount * 2


static func make(p_amount: int) -> ValueHelper:
	var helper := ValueHelper.new()
	helper.amount = p_amount
	return helper
