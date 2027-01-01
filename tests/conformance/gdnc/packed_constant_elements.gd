# Godot leaves a plain [...] an Array in a constant typed Dictionary or Array
# of packed arrays, though the declared type says otherwise: what reads it
# goes by the value.
const FIRST: StringName = &"first"
const TIMES: Dictionary[StringName, PackedFloat32Array] = {
	FIRST: [0.25, 0.5],
}
const ROWS: Array[PackedInt32Array] = [[1, 2], [3]]
const POINTS: Dictionary[StringName, PackedVector2Array] = {&"first": [Vector2(1, 2), Vector2(3, 4)]}
const NAMES: Dictionary[int, PackedStringArray] = {1: ["a", "b"], 2: []}

var held: Dictionary[StringName, PackedFloat32Array] = TIMES


func test():
	var name := FIRST
	var zero := 0
	print("call ", told(TIMES[name]), told(TIMES.first), told(TIMES[FIRST]))
	print("row ", rows(ROWS[0]), rows(ROWS[zero]))
	print("names ", texts(NAMES[zero + 1]), texts(NAMES[zero + 2]))
	print("static ", stated(TIMES[name]))
	print("member ", told(held[name]), told(self.held[name]))
	print("through ", through(TIMES, name), through_rows(ROWS, zero))
	print("returned ", told(given(name)))
	print("by name ", call("told", TIMES[name]), told.call(TIMES[name]))
	print("default ", defaulted(name))
	var kept := TIMES
	print("local ", told(kept[name]))
	var typed: PackedFloat32Array = TIMES[name]
	print("typed local ", told(typed))
	var untyped = TIMES[name]
	print("untyped ", typeof(untyped), " ", untyped, " ", told(untyped))
	print("untyped size ", untyped.size(), " ", untyped[1])
	print("typeof ", typeof(TIMES[name]), " ", typeof(ROWS[zero]), " ", TIMES[name])
	print("get ", told(TIMES.get(name)), typeof(TIMES.get(name)))
	print("text ", str(TIMES[name]), " %s" % [TIMES[name]])
	for row in ROWS:
		print("loop ", rows(row), typeof(row))
	for row in ROWS as Array:
		print("untyped loop ", rows(row), typeof(row), row.size())
	for value in TIMES.values():
		print("values ", told(value), typeof(value))
	print("ternary ", told(TIMES[name] if zero == 0 else PackedFloat32Array()))
	var made := Taker.new(TIMES[name])
	print("made ", made.moments, typeof(made.moments))
	made.moments = TIMES[name]
	print("set ", typeof(made.moments))
	Taker.shared = TIMES[name]
	print("set static ", typeof(Taker.shared))
	made.take(TIMES[name])
	print("set on self ", typeof(made.moments))
	print("two ", both(TIMES[name], ROWS[zero]))
	var line := Line2D.new()
	line.points = POINTS[name]
	print("engine property ", line.points)
	line.free()
	var own := Own.new()
	own.take(name)
	own.free()
	var lambda := func(moments: PackedFloat32Array): return typeof(moments)
	print("lambda ", lambda.call(TIMES[name]))


class Own extends Line2D:
	func take(name: StringName) -> void:
		points = POINTS[name]
		print("own engine property ", points)


class Taker:
	static var shared: PackedFloat32Array
	var moments: PackedFloat32Array

	func _init(from: PackedFloat32Array) -> void:
		moments = from

	func take(from) -> void:
		self.moments = from


func told(moments: PackedFloat32Array) -> String:
	return "%s size %d last %s; " % [type_string(typeof(moments)), moments.size(), moments[1]]


static func stated(moments: PackedFloat32Array) -> int:
	var count := 0
	for moment in moments:
		count += int(moment * 4)
	return count


func both(moments: PackedFloat32Array, row: PackedInt32Array) -> String:
	return told(moments) + rows(row)


func rows(row: PackedInt32Array) -> String:
	return "%s %d %d; " % [type_string(typeof(row)), row.size(), row[0]]


func texts(names: PackedStringArray) -> String:
	return "%s %s; " % [type_string(typeof(names)), ",".join(names)]


func through(times: Dictionary[StringName, PackedFloat32Array], name: StringName) -> String:
	return told(times[name])


func through_rows(list: Array[PackedInt32Array], index: int) -> String:
	return rows(list[index])


func given(name: StringName) -> PackedFloat32Array:
	return TIMES[name]


func defaulted(name: StringName, moments: PackedFloat32Array = TIMES[name]) -> int:
	return typeof(moments)
