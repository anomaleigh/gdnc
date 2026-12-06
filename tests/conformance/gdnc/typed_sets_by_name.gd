# Typed members set by name (set() and through untyped values): values of
# the member's own type taken as they are, others converted or refused,
# with and without setter functions, the member set to itself, and a setter
# that changes the variable its value came from before reading it.
class Holder:
	var count := 0
	var ratio := 0.5
	var label := ""
	var spot := Vector2.ZERO
	var tags: PackedStringArray
	var level := 1:
		set(value):
			print("level setter ", value)
			level = value
	var title := "":
		set(value):
			source.title_source = "changed"
			print("title setter ", value)
			title = value
	var source: Holder
	var title_source := "original"


func test():
	var holder := Holder.new()
	holder.source = holder
	var untyped = holder
	holder.set("count", 3)
	untyped.count = 4.7
	holder.set("ratio", 2)
	untyped.ratio = 1.25
	holder.set("label", "text")
	untyped.label = &"name"
	holder.set("spot", Vector2i(2, 3))
	untyped.spot = Vector2(1.5, 2.5)
	holder.set("tags", PackedStringArray(["a"]))
	untyped.tags = ["b", "c"]
	print(holder.count, " ", holder.ratio, " ", holder.label, " ", holder.spot, " ", holder.tags)
	untyped.label = untyped.label
	holder.set("tags", holder.tags)
	print(holder.label, " ", holder.tags)
	holder.set("level", 5)
	untyped.level = 6.9
	print(holder.level)
	untyped.title = untyped.title_source
	print(holder.title, " ", holder.title_source)
	holder.set("count", "not a number")
	print(holder.count)
	var total := 0
	for i in 1000:
		untyped.count = i
		total += holder.count
	print(total)
