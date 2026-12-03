# Setters and getters (Phase 3a): inline set/get blocks and named functions.
# Inside the class, assigning the member goes through the setter, except in
# the setter itself (no recursion); `self.x` goes through it too. From
# outside, dynamic access and set()/get() go through them as well, with the
# member's type conversion first.
var health := 10:
	set(value):
		print("set health ", value)
		health = clampi(value, 0, 100)
	get:
		return health + 1000

var label: String = "x":
	set = set_label, get = get_label

var calls := 0


func set_label(value: String):
	calls += 1
	label = value + "!"


func get_label() -> String:
	return label.to_upper()


func test():
	print(health)
	health = 150
	print(health)
	self.health = -5
	print(self.health)
	health += 1
	print(health)
	label = "a"
	print(label, " ", calls)
	var me = self
	me.health = 42
	print(me.health)
	me.health = 2.9 # Converted to int before the setter runs.
	print(me.health)
	set("label", "b")
	print(get("label"), " ", calls)
	set("health", "not a number") # Converted with int's constructor: 0.
	print(health)
