# Benchmarks for tools/bench.py, one per category of requirements.md §6.6:
# typed maths, untyped logic and engine-heavy code, plus the two ways the
# engine calls into a script (dynamic calls by name, signals), which is
# where the runtime bridge sits. Each prints its name, its result (which
# must be identical interpreted and compiled) and its time in microseconds.
#
# The game_* benchmarks are game logic in the shape of a board game's AI
# (battle-board's): typed objects of the project's own classes, their
# members, typed arrays of them, small copies, and helper functions taking
# them. Each exercises one path that compiled code once took generically
# (tools/census.py counts them); game_match and game_values add `match`,
# values built from components and typed reads from untyped containers, and
# game_helpers small helper functions with non-scalar parameters, and
# game_untyped_members members read and set by name, game_strings Strings,
# StringNames and packed arrays copied around, game_grid grid maths,
# game_packed packed arrays' elements and sizes, game_names states and
# names compared, game_vectors the vector, transform and colour maths of
# a 3D game, game_ui the text, names, paths and metadata of a user
# interface passed to and from the engine, game_validity objects checked
# with is_instance_valid() and asked their class, game_object_compare
# objects compared with == and !=, game_hierarchy objects of
# a class hierarchy tested and passed as their base classes, and the dict_*
# benchmarks Dictionaries: String, StringName and int keys, untyped and
# typed, read, written, tested and iterated, and read with an empty Array or
# Dictionary as the default. untyped_containers is untyped code on
# containers: Arrays indexed by untyped values, get() and has() of String
# keys through untyped values, and objects compared with null.
#
# The patterns real games use often that the benchmarks above do not:
# engine_object_calls engine methods returning objects (children, parent,
# a node by path, the scene tree), game_autoloads autoloads read by name,
# game_spawn a scripted scene instantiated and freed and objects of the
# script's own classes copied after making a Callable of a method,
# game_typed_literals typed Array and Dictionary literals built in a loop,
# game_typed_loops loops into typed variables over typed and packed arrays
# and over an untyped value holding an Array, game_utilities the utility
# functions left to the engine, game_callables a lambda called, game_casts
# `as`, str() and Dictionary.size(), game_coroutines a coroutine called
# where it does not suspend, and game_duplicate a scripted node duplicated.
#
# The patterns a second look at the compiled output found no benchmark
# for: game_lambdas lambdas made and passed to filter(), map(), any() and
# sort_custom(), game_self_lambdas a lambda reading its object's members,
# game_variant_utilities the utility functions that take Variants (max,
# clamp, lerp...), engine_variant_args engine methods taking or returning
# Variants and typed arrays (metadata, ConfigFile, get(), get_children()),
# game_await a coroutine suspended and resumed by a signal, game_self_args
# `self`, a method and a signal used as values, game_member_lines members
# of a script-typed object and of a scripted node read over several lines
# and branches, game_untyped_values literals, fields, constructors and
# calls with untyped values, and game_setters members holding objects and
# typed arrays set directly and by name, scripted objects made through an
# untyped class, and methods overridden in a subclass, game_instances
# objects of the script's own classes made and dropped, and
# game_script_values static functions and new() called on a class held in
# a variable, and engine_defaults engine methods given only some arguments,
# the rest their defaults (a vector, a StringName), and
# engine_heap_results engine methods and properties returning a packed
# array, an Array, a NodePath or a Dictionary.
#
# game_folded_constants reads constants Godot folds to a value that depends
# on the machine (sin(), cos(), pow(), `**`, a rotation), which compiled
# code computes once on the device, in a loop; game_folded_divisors divides
# integers by such constants (`i / 2 ** 10`).
#
# game_packed_temporaries reads a packed array through a function and then
# appends to it, as a game keeps a list it also hands out. GDScript drops
# the statement's temporary at the statement's end; compiled code keeps it
# until the slot is reused, which costs nothing while it shares the
# Variant's array (no copy-on-write copy at the append), and would make
# every append copy the array if it held its own copy of it.
#
# game_typed_checks takes a typed Array of a script class from an untyped
# value (a conditional expression), as AI code picks one side's pieces:
# each assignment checks the Array's element type and script.
#
# game_scripted_props reads and writes engine properties of a scripted node
# held in a variable of its engine class, as code reaches another node
# (`body.position` in a collision handler): Object::get() and set() ask
# the node's script for _get() and _set() first.
#
# game_self_members is a particle step whose arrays, counters, vector and
# variable with a setter are reached through `self.`, as many write every
# variable of a script, one array untyped. game_self_untyped is one with no
# types at all.
#
# game_recursion walks a grid and a tree of pieces with functions that call
# themselves, as pathfinding, flood fills and a board game's search do.
#
# game_text_arguments passes String and StringName constants to helper
# functions, as games name items, states and animations in calls.
#
# game_dictionary_names reads and writes a Dictionary's String keys as fields
# (`item.count += 1`), as games use save data, JSON and table literals.
# game_property_writes sets an engine object's properties through an untyped
# parameter. game_type_tests asks the kind of a node that mostly is another
# (`body is Enemy`, `node as Control`), as collision and input handlers do.
# game_loads loads a file that is loaded already.
# game_choices looks a value up in a list written in place
# (`state in [State.RUN, State.JUMP]`), as state machines and input do.
# game_characters reads a text a character at a time (`line[i] == "#"`), as
# level files and small parsers do.
# game_packed_maths limits, fades and compares numbers in packed arrays
# (`heat[i] = clampf(heat[i] - absf(wind[i]) * 0.1, 0.0, 9.0)`), as
# simulations of heat, water and damage do. game_packed_colors fades and
# tints a PackedColorArray, as code drawing gradients and vertex colours does.
# game_packed_search looks for ids in packed arrays, short and long
# (`if id in owned`), as inventories, unlocks and grids of tiles do.
# game_watched_values reads variables whose setter emits a signal (health),
# as bars, AI and scores do.
# game_text_tests asks how names, paths and commands begin and end, and
# whether a name is set.
# game_array_reads asks Arrays for their first and last element and whether
# they hold an id, a name or a node, as queues, tags and target lists do.
# game_counts_after_if counts in an untyped packed array after an untyped
# `if` that is not taken, as waves and turns checking a limit do.
# game_untyped_negation bounces something between two walls in untyped code
# (`if place < -wall: speed = -speed`).
# game_packed_copies scales a copy of an outline and sums it beside the
# original (`var px := outline.duplicate()`), as drawing code does.
# game_mixed_names compares names with texts (`node.name == "Door"`, an id read
# from a file with `&"door"`), as triggers and dialogue do.
# game_text_formats makes a clock, a score line and a label with `%`.
#
# self_simulation and self_simulation_untyped move entities kept in packed
# arrays of a script that writes every member as `self.x`, typed and
# untyped: GDScript compiles most uses of `self.x` to a lookup by name.
#
# The grit_* benchmarks are Grit's (grit_compute.gd, grit_simulation.gd),
# with Grit's inputs: integer and float loops, particles, string building,
# an untyped Dictionary, node creation, and node properties.
extends Node

const GritCompute = preload("res://grit_compute.gd")
const GritSimulation = preload("res://grit_simulation.gd")
const SelfSimulation = preload("res://self_simulation.gd")
const SelfSimulationUntyped = preload("res://self_simulation_untyped.gd")
const Spawned = preload("res://spawned.tscn")
const N := 4_000_000
# Times each benchmark is called in one launch: a browser runs a first call
# in code it compiled quickly, later ones in optimised code (tools/bench.py,
# timings()).
const CALLS := 6
const SLOPE := sin(deg_to_rad(30.0))
const SPIN := Transform2D(PI / 8, Vector2.ZERO)

signal pinged(value: int)

enum State { IDLE, WALK, RUN, JUMP, FALL = 10 }


class PieceDef:
	var side := 0
	var move_range := 3
	var health := 10


class Unit:
	var power := 1


class Soldier extends Unit:
	var rank := 2


class Archer extends Soldier:
	var arrows := 3


class Piece:
	var id := 0
	var square := Vector2i.ZERO
	var health := 10
	var worth := 1.0
	var def: PieceDef

	func copy() -> Piece:
		var other := Piece.new()
		other.id = id
		other.square = square
		other.health = health
		other.worth = worth
		other.def = def
		return other


class Fighter:
	signal hurt
	var health := 0:
		set(value):
			health = value
			hurt.emit()
	var speed := 3.0:
		set(value):
			speed = value


class Shape:
	var sides := 1

	func area() -> int:
		return sides


class Square extends Shape:
	func area() -> int:
		return sides * 4


class Setup:
	var def: PieceDef
	var squares: Array[Vector2i] = []
	var health := 0


class Token:
	var value := 1

	func ping() -> int:
		return value

	func callback() -> Callable:
		return ping

	static func doubled(p_value: int) -> int:
		return p_value * 2


class Ship extends Node2D:
	const MAX_FUEL := 100.0
	signal docked
	var fuel := 1.0

	func refuel() -> void:
		fuel = MAX_FUEL

var counter := 0
var packed_store := PackedInt32Array()
var bonus := 3
var sieve_primes: Array[int] = []
var sieve_count := 0


func _ready() -> void:
	var calls := CALLS
	# tools/layout_bench.py asks for more calls (++ --calls=N): a steadier settled median.
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--calls="):
			calls = maxi(2, int(arg.trim_prefix("--calls=")))
	for i in range(calls):
		await run_all()
	print("finished")
	get_tree().quit()


func run_all() -> void:
	var start := Time.get_ticks_usec()
	var int_result := typed_int(N)
	report("typed_int", int_result, start)
	start = Time.get_ticks_usec()
	var float_result := typed_float(N)
	report("typed_float", float_result, start)
	start = Time.get_ticks_usec()
	var untyped_result = untyped_logic(N)
	report("untyped_logic", untyped_result, start)
	start = Time.get_ticks_usec()
	var vector_result := vector_math(N)
	report("vector_math", vector_result, start)
	start = Time.get_ticks_usec()
	var node_result := node_properties(N)
	report("node_properties", node_result, start)
	start = Time.get_ticks_usec()
	var call_result := engine_calls(N)
	report("engine_calls", call_result, start)
	start = Time.get_ticks_usec()
	var builtin_result := typed_builtin(N)
	report("typed_builtin", builtin_result, start)
	start = Time.get_ticks_usec()
	report("indexing", indexing(N), start)
	start = Time.get_ticks_usec()
	report("dynamic_calls", dynamic_calls(N), start)
	start = Time.get_ticks_usec()
	report("signal_dispatch", signal_dispatch(N), start)
	start = Time.get_ticks_usec()
	report("typed_calls", typed_calls(N), start)
	start = Time.get_ticks_usec()
	report("cross_script_calls", cross_script_calls(N), start)
	start = Time.get_ticks_usec()
	report("mixed_overrides", mixed_overrides(N), start)
	start = Time.get_ticks_usec()
	report("member_leaf", member_leaf(N), start)
	start = Time.get_ticks_usec()
	report("packed_argument", packed_argument(N), start)
	start = Time.get_ticks_usec()
	report("coroutine_buffer", await coroutine_buffer(N), start)
	var pieces := make_pieces(64)
	start = Time.get_ticks_usec()
	report("game_members", game_members(N, pieces), start)
	start = Time.get_ticks_usec()
	report("game_copies", game_copies(N, pieces), start)
	start = Time.get_ticks_usec()
	report("game_typed_arrays", game_typed_arrays(N), start)
	start = Time.get_ticks_usec()
	report("game_typed_paths", game_typed_paths(N), start)
	start = Time.get_ticks_usec()
	report("game_object_calls", game_object_calls(N, pieces), start)
	start = Time.get_ticks_usec()
	report("game_conversions", game_conversions(N), start)
	start = Time.get_ticks_usec()
	report("game_loops", game_loops(N, pieces), start)
	start = Time.get_ticks_usec()
	report("game_match", game_match(N), start)
	start = Time.get_ticks_usec()
	report("game_values", game_values(N), start)
	start = Time.get_ticks_usec()
	report("game_helpers", game_helpers(N, pieces), start)
	start = Time.get_ticks_usec()
	report("game_untyped_members", game_untyped_members(N, pieces), start)
	start = Time.get_ticks_usec()
	report("game_strings", game_strings(N), start)
	start = Time.get_ticks_usec()
	report("game_grid", game_grid(N), start)
	start = Time.get_ticks_usec()
	report("game_packed", game_packed(N), start)
	start = Time.get_ticks_usec()
	report("game_self_members", Swarm.new().game_self_members(N), start)
	start = Time.get_ticks_usec()
	report("game_self_untyped", UntypedSwarm.new().game_self_untyped(N), start)
	start = Time.get_ticks_usec()
	report("game_recursion", game_recursion(N), start)
	start = Time.get_ticks_usec()
	report("game_names", game_names(N), start)
	start = Time.get_ticks_usec()
	report("game_text_arguments", game_text_arguments(N), start)
	start = Time.get_ticks_usec()
	report("game_vectors", game_vectors(N), start)
	start = Time.get_ticks_usec()
	report("game_shape_methods", game_shape_methods(N), start)
	start = Time.get_ticks_usec()
	report("game_ui", game_ui(N), start)
	start = Time.get_ticks_usec()
	report("game_validity", game_validity(N), start)
	start = Time.get_ticks_usec()
	report("game_object_compare", game_object_compare(N), start)
	start = Time.get_ticks_usec()
	report("game_hierarchy", game_hierarchy(N), start)
	start = Time.get_ticks_usec()
	report("dict_string_keys", dict_string_keys(N), start)
	start = Time.get_ticks_usec()
	report("dict_name_keys", dict_name_keys(N), start)
	start = Time.get_ticks_usec()
	report("dict_typed", dict_typed(N), start)
	start = Time.get_ticks_usec()
	report("dict_iterate", dict_iterate(N), start)
	start = Time.get_ticks_usec()
	report("dict_get_default", dict_get_default(N), start)
	start = Time.get_ticks_usec()
	report("untyped_containers", untyped_containers(N), start)
	start = Time.get_ticks_usec()
	report("script_engine_props", script_engine_props(N), start)
	start = Time.get_ticks_usec()
	report("engine_object_calls", engine_object_calls(N), start)
	start = Time.get_ticks_usec()
	report("game_autoloads", game_autoloads(N), start)
	start = Time.get_ticks_usec()
	report("game_spawn", game_spawn(N), start)
	start = Time.get_ticks_usec()
	report("game_typed_literals", game_typed_literals(N), start)
	start = Time.get_ticks_usec()
	report("game_typed_loops", game_typed_loops(N), start)
	start = Time.get_ticks_usec()
	report("game_utilities", game_utilities(N), start)
	start = Time.get_ticks_usec()
	report("game_callables", game_callables(N), start)
	start = Time.get_ticks_usec()
	report("game_casts", game_casts(N), start)
	start = Time.get_ticks_usec()
	report("game_coroutines", await game_coroutines(N), start)
	start = Time.get_ticks_usec()
	report("game_duplicate", game_duplicate(N), start)
	start = Time.get_ticks_usec()
	report("game_lambdas", game_lambdas(N), start)
	start = Time.get_ticks_usec()
	report("game_self_lambdas", game_self_lambdas(N), start)
	start = Time.get_ticks_usec()
	report("game_variant_utilities", game_variant_utilities(N), start)
	start = Time.get_ticks_usec()
	report("engine_variant_args", engine_variant_args(N), start)
	start = Time.get_ticks_usec()
	report("game_await", game_await(N), start)
	start = Time.get_ticks_usec()
	report("game_self_args", game_self_args(N), start)
	start = Time.get_ticks_usec()
	report("game_member_lines", game_member_lines(N, pieces), start)
	start = Time.get_ticks_usec()
	report("game_untyped_values", game_untyped_values(N, pieces), start)
	start = Time.get_ticks_usec()
	report("game_setters", game_setters(N, pieces), start)
	start = Time.get_ticks_usec()
	report("game_instances", game_instances(N), start)
	start = Time.get_ticks_usec()
	report("game_script_values", game_script_values(N), start)
	start = Time.get_ticks_usec()
	report("engine_defaults", engine_defaults(N), start)
	start = Time.get_ticks_usec()
	report("engine_heap_results", engine_heap_results(N), start)
	start = Time.get_ticks_usec()
	report("game_folded_constants", game_folded_constants(N), start)
	start = Time.get_ticks_usec()
	report("game_folded_divisors", game_folded_divisors(N), start)
	start = Time.get_ticks_usec()
	report("game_packed_temporaries", game_packed_temporaries(N), start)
	start = Time.get_ticks_usec()
	report("game_typed_checks", game_typed_checks(N, pieces), start)
	start = Time.get_ticks_usec()
	report("game_scripted_props", game_scripted_props(N), start)
	start = Time.get_ticks_usec()
	report("game_sieve", game_sieve(N * 5), start)
	start = Time.get_ticks_usec()
	report("game_sieve_untyped", game_sieve_untyped(N * 5), start)
	start = Time.get_ticks_usec()
	report("game_sieve_array", game_sieve_array(N * 5), start)
	start = Time.get_ticks_usec()
	report("untyped_len", untyped_len(N), start)
	start = Time.get_ticks_usec()
	report("game_untyped_filter", game_untyped_filter(N), start)
	start = Time.get_ticks_usec()
	report("game_untyped_counts", game_untyped_counts(N), start)
	start = Time.get_ticks_usec()
	report("game_local_branches", game_local_branches(N), start)
	start = Time.get_ticks_usec()
	report("game_untyped_clamps", game_untyped_clamps(), start)
	start = Time.get_ticks_usec()
	report("game_untyped_int_utilities", game_untyped_int_utilities(N), start)
	start = Time.get_ticks_usec()
	report("game_untyped_vectors", game_untyped_vectors(), start)
	start = Time.get_ticks_usec()
	report("game_untyped_packed_loops", game_untyped_packed_loops(N), start)
	start = Time.get_ticks_usec()
	report("game_counts_after_if", game_counts_after_if(N, N), start)
	start = Time.get_ticks_usec()
	report("game_untyped_negation", game_untyped_negation(N, 50.0, 0.75), start)
	start = Time.get_ticks_usec()
	report("game_packed_copies", game_packed_copies(N), start)
	start = Time.get_ticks_usec()
	report("game_mixed_names", game_mixed_names(N), start)
	start = Time.get_ticks_usec()
	report("game_dictionary_names", game_dictionary_names(N), start)
	start = Time.get_ticks_usec()
	report("game_property_writes", game_property_writes(N), start)
	start = Time.get_ticks_usec()
	report("game_type_tests", game_type_tests(N), start)
	start = Time.get_ticks_usec()
	report("game_loads", game_loads(N), start)
	start = Time.get_ticks_usec()
	report("game_choices", game_choices(N), start)
	start = Time.get_ticks_usec()
	report("game_characters", game_characters(N), start)
	start = Time.get_ticks_usec()
	report("game_packed_maths", game_packed_maths(N), start)
	start = Time.get_ticks_usec()
	report("game_packed_colors", game_packed_colors(N), start)
	start = Time.get_ticks_usec()
	report("game_packed_search", game_packed_search(N), start)
	start = Time.get_ticks_usec()
	report("game_watched_values", game_watched_values(N), start)
	start = Time.get_ticks_usec()
	report("game_array_reads", game_array_reads(N), start)
	start = Time.get_ticks_usec()
	report("game_text_tests", game_text_tests(N), start)
	start = Time.get_ticks_usec()
	report("game_text_formats", game_text_formats(N), start)
	run_self_simulation("self_simulation", SelfSimulation.new())
	run_self_simulation("self_simulation_untyped", SelfSimulationUntyped.new())
	run_grit()


# Setting up is not timed.
func run_self_simulation(name: String, simulation: RefCounted) -> void:
	simulation.setup(50_000, 50.0)
	var start := Time.get_ticks_usec()
	for i in range(3):
		simulation.step(1.0 / 60.0)
		simulation.pack_transforms()
	report(name, var_to_str(simulation.checksum()), start)


func run_grit() -> void:
	var start := Time.get_ticks_usec()
	report("grit_sum_to", GritCompute.sum_to(20000000), start)
	start = Time.get_ticks_usec()
	report("grit_collatz_steps", GritCompute.collatz_steps(300000), start)
	start = Time.get_ticks_usec()
	report("grit_count_primes", GritCompute.count_primes(200000), start)
	start = Time.get_ticks_usec()
	report("grit_mandelbrot", GritCompute.mandelbrot(300, 200), start)
	var simulation := GritSimulation.new()
	add_child(simulation)
	start = Time.get_ticks_usec()
	report("grit_particles", var_to_str(simulation.simulate_particles(2000, 300)), start)
	start = Time.get_ticks_usec()
	report("grit_build_text", simulation.build_text(200000), start)
	start = Time.get_ticks_usec()
	report("grit_count_keys", simulation.count_keys(1000000), start)
	start = Time.get_ticks_usec()
	report("grit_spawn_nodes", simulation.spawn_nodes(20000), start)
	start = Time.get_ticks_usec()
	report("grit_node_properties", var_to_str(simulation.move_nodes(1000, 500)), start)
	start = Time.get_ticks_usec()
	report("grit_self_properties", var_to_str(simulation.move_self(500000)), start)
	simulation.free()


func report(name: String, result: Variant, start: int) -> void:
	print("%s %s %d" % [name, result, Time.get_ticks_usec() - start])


func typed_int(n: int) -> int:
	var total := 0
	for i in range(n):
		total = total * 31 + i
		if total > 1_000_000_007:
			total -= 1_000_000_007
	return total


func typed_float(n: int) -> float:
	var x := 0.0
	var step := 0.25
	for i in range(n):
		x = x * 0.9999 + step
		step = 0.5 - step
	return x


func untyped_logic(n):
	var counts = {}
	var total = 0
	for i in range(n / 4):
		var key = i % 97
		if counts.has(key):
			counts[key] += 1
		else:
			counts[key] = 1
		total += counts[key]
	return total


func vector_math(n: int) -> float:
	var v := Vector2(1.0, 2.0)
	var total := 0.0
	for i in range(n / 4):
		v = v.rotated(0.01) * 1.0001
		total += v.length()
	return total


func node_properties(n: int) -> float:
	var node := Node2D.new()
	for i in range(n / 10):
		node.position.x += 1.0
	var result := node.position.x
	node.free()
	return result


func engine_calls(n: int) -> float:
	var node := Node2D.new()
	for i in range(n / 10):
		node.set_rotation(node.get_rotation() + 0.001)
	var result := node.get_rotation()
	node.free()
	return result


func typed_builtin(n: int) -> int:
	var text: String = "hello world"
	var ints := PackedInt32Array()
	var total := 0
	for i in range(n / 10):
		total += text.length() + text.find("o", 5)
		ints.push_back(i)
	return total + ints.size()


func indexing(n: int) -> float:
	var values := PackedFloat64Array()
	values.resize(64)
	var items: Array[float] = []
	items.resize(64)
	var total := 0.0
	for i in range(n / 4):
		var j := i % 64
		values[j] = values[j] + 1.0
		items[j] = values[j]
		total += items[j]
	return total


func tiny(value: int) -> void:
	counter += value


# Calls by name on an untyped reference: the engine finds the script
# instance and calls the method (the bridge's instance_call, or
# GDScriptInstance::callp interpreted).
func dynamic_calls(n: int) -> int:
	counter = 0
	var target = self
	for i in range(n / 10):
		target.tiny(1)
	return counter


# Signal emissions into a connected script method: the engine calls it
# through the script instance on every emission.
func signal_dispatch(n: int) -> int:
	counter = 0
	pinged.connect(tiny)
	for i in range(n / 10):
		pinged.emit(1)
	pinged.disconnect(tiny)
	return counter


func add(a: int, b: int) -> int:
	return a + b


# A typed helper function called in a loop: a direct call between compiled
# functions.
func typed_calls(n: int) -> int:
	var total := 0
	for i in range(n / 4):
		total = add(total, i) % 1_000_003
	return total


func cross_script_calls(n: int) -> int:
	var total := 0
	for i in range(n / 4):
		total = SpawnedNode.combine(total, i) % 1_000_003
	return total


func make_pieces(count: int) -> Array[Piece]:
	var def := PieceDef.new()
	var pieces: Array[Piece] = []
	for i in count:
		var p := Piece.new()
		p.id = i
		p.square = Vector2i(i % 8, i / 8)
		p.health = 5 + i % 7
		p.worth = 1.0 + i % 3
		p.def = def
		pieces.append(p)
	return pieces


# Members of other objects, read and set (`p.square`, `p.def.move_range`).
func game_members(n: int, pieces: Array[Piece]) -> int:
	var total := 0
	for i in range(n / 64):
		var p := pieces[i % 64]
		total += p.square.x + p.square.y + p.health + p.def.move_range
		p.health = (p.health + 1) % 17
	return total


# Small objects created and copied, as a search copies its state.
func game_copies(n: int, pieces: Array[Piece]) -> int:
	var total := 0
	for i in range(n / 400):
		var copy := pieces[i % 64].copy()
		total += copy.health
	return total


# Elements of typed arrays read and written.
func game_typed_arrays(n: int) -> float:
	var squares: Array[Vector2i] = []
	var worths: Array[float] = []
	for i in 64:
		squares.append(Vector2i(i % 8, i / 8))
		worths.append(float(i))
	var total := 0.0
	for i in range(n / 8):
		var j := i % 64
		var to := squares[j]
		total += worths[j] * (to.x - to.y)
		worths[j] = worths[j] * 0.5 + 1.0
	return total


# A path followed as games often keep one: waypoints in an Array[Vector2]
# and tints in an Array[Color], each element read into a typed value to
# step towards the next waypoint and blend the tint.
func game_typed_paths(n: int) -> float:
	var waypoints: Array[Vector2] = []
	var tints: Array[Color] = []
	for i in 16:
		waypoints.append(Vector2(cos(i * 0.4), sin(i * 0.4)) * (10.0 + i))
		tints.append(Color(i / 16.0, 0.5, 1.0 - i / 16.0))
	var position := Vector2.ZERO
	var total := 0.0
	var target := 0
	for step in range(n / 32):
		var goal: Vector2 = waypoints[target]
		position = position.move_toward(goal, 0.75)
		if position.distance_squared_to(goal) < 0.01:
			target = (target + 1) % waypoints.size()
		var tint: Color = tints[target].lerp(tints[(target + 1) % tints.size()], 0.5)
		total += tint.r + position.x * 0.001
	return total


static func reach(attacker: Piece, targets: Array[Piece], worths: Array[float]) -> float:
	var at := attacker.square
	var best := 0.0
	for i in 4:
		var to := targets[i].square
		if absi(to.x - at.x) + absi(to.y - at.y) <= attacker.def.move_range:
			best = maxf(best, worths[i])
	return best


# Helper functions taking objects and typed arrays.
func game_object_calls(n: int, pieces: Array[Piece]) -> float:
	var worths: Array[float] = [1.0, 2.0, 3.0, 4.0]
	var total := 0.0
	for i in range(n / 64):
		total += reach(pieces[i % 64], pieces, worths)
	return total


# int(), float() and bool conversions of typed values.
func game_conversions(n: int) -> float:
	var total := 0.0
	for i in range(n / 4):
		total += float(i % 13) + int(total) % 3 + int(i % 5 > 2)
	return total


# `for` over a typed array of objects and over an int.
func game_loops(n: int, pieces: Array[Piece]) -> int:
	var total := 0
	for _i in range(n / 256):
		for p: Piece in pieces:
			total += p.id
		for k in 4:
			total += k
	return total


# A state machine: `match` on a typed enum and on an untyped value, typeof(),
# and bit flags.
func game_match(n: int) -> int:
	var state := State.IDLE
	var total := 0
	var events: Array = [1, "jump", 2.5, null]
	for i in range(n / 16):
		match state:
			State.IDLE, State.WALK:
				state = State.RUN if i & 1 else State.WALK
			State.RUN:
				state = State.JUMP
			State.JUMP:
				state = State.FALL
			_:
				state = State.IDLE
		var event = events[i & 3]
		match event:
			1, 2:
				total += 1
			"jump":
				total += 2
			_:
				total += typeof(event)
		total = (total ^ (state << 2)) & 0xFFFF
	return total


# Values built from typed components (Vector2(x, y), Vector3i(...)), typed
# reads from untyped containers, and Array.size().
func game_values(n: int) -> float:
	var row = {"speed": 2.0, "cells": PackedInt32Array([1, 2, 3])}
	var steps: Array = [0.5, 1.0, 1.5]
	var total := 0.0
	for i in range(n / 16):
		var speed: float = row["speed"]
		var cells: PackedInt32Array = row["cells"]
		var dir := Vector2(speed * (i % 7), -speed)
		var cell := Vector3i(i % 5, cells[i % 3], i & 1)
		total += dir.x + dir.y + cell.y + steps.size() + float(steps.is_empty())
	return total


# Small helpers called in a loop, where the call is most of the work:
# parameters and results of the project's classes, vectors, typed arrays,
# Strings and untyped values.
func game_helpers(n: int, pieces: Array[Piece]) -> int:
	var names: Array[String] = ["pawn", "rook", "mage", "giant"]
	var total := 0
	for i in range(n / 16):
		var p := pieces[i & 63]
		var to := step_toward(p.square, Vector2i(i & 7, 3))
		if is_near(p, to):
			total += 1
		total += piece_score(p, pieces) + tag(names[i & 3]).length()
		total += pick(i & 1, 2)
		total += other_of(p, pieces).id
	return total


func step_toward(from: Vector2i, to: Vector2i) -> Vector2i:
	return from + (to - from).sign()


func is_near(p: Piece, square: Vector2i) -> bool:
	return absi(p.square.x - square.x) + absi(p.square.y - square.y) <= 2


func piece_score(p: Piece, all: Array[Piece]) -> int:
	return p.health + all.size()


func tag(text: String) -> String:
	return text


func pick(a, b):
	return a if a else b


func other_of(p: Piece, all: Array[Piece]) -> Piece:
	return all[(p.id + 1) & 63]


# Members of the project's objects through untyped values: by name,
# through the engine, as get(), set() and the inspector reach them.
func game_untyped_members(n: int, pieces: Array[Piece]) -> float:
	var total := 0.0
	for i in range(n / 16):
		var p = pieces[i & 63]
		total += p.id + p.worth + p.square.x
		p.health = p.health + 0
	return total


# Strings, StringNames and packed arrays passed around as game code does:
# names and states copied between variables, typed arrays and a
# dictionary keyed by name.
func game_strings(n: int) -> int:
	var names: Array[String] = ["pawn", "rook", "mage", "giant"]
	var states: Array[StringName] = [&"idle", &"walk", &"run", &"jump"]
	var shapes: Array[PackedInt32Array] = [PackedInt32Array([1, 2]), PackedInt32Array([3])]
	var by_name := {}
	var total := 0
	for i in range(n / 16):
		var name := names[i & 3]
		var state := states[(i >> 2) & 3]
		var shape := shapes[i & 1]
		by_name[name] = state
		var label: String = name
		total += label.length() + shape.size() + int(by_name[name] == state)
	return total


# Grid and tile maths: floori(), posmod(), wrapi(), lerpf() and the
# component-wise abs(), sign() and min() of Vector2i.
func game_grid(n: int) -> float:
	var total := 0.0
	var origin := Vector2i(3, 4)
	for i in range(n / 16):
		var x := i * 0.37
		var cell := Vector2i(floori(x), posmod(i, 7))
		var step := (cell - origin).sign()
		var span := (cell - origin).abs().min(Vector2i(5, 5))
		total += lerpf(float(span.x), float(span.y), 0.25) + step.x + wrapi(i, -3, 4) + ceili(x * 0.5) - roundi(x)
	return total


# Packed arrays as mesh and grid code uses them: vectors and floats read,
# bytes read and written, and size().
func game_packed(n: int) -> float:
	var points := PackedVector3Array()
	var heights := PackedFloat32Array()
	var flags := PackedByteArray()
	for i in 64:
		points.append(Vector3(i, i * 0.5, -i))
		heights.append(i * 0.25)
		flags.append(i & 1)
	var total := 0.0
	for i in range(n / 8):
		var j := i % points.size()
		var p := points[j]
		total += p.x + p.y * heights[j]
		flags[j] = (flags[j] + 1) & 255
		total += flags[j]
	return total


func game_recursion(n: int) -> int:
	var total := 0
	for i in range(n / 262144):
		total += search(12, i)
		var cells := PackedByteArray()
		cells.resize(32 * 32)
		total += flood(cells, i & 31, 5)
		total += flood_fill(cells, 40)
	return total


# A two-way search to `depth`, its score a plain number.
func search(depth: int, score: int) -> int:
	if depth == 0:
		return score & 7
	return maxi(search(depth - 1, score * 3 + 1), -search(depth - 1, score + depth))


func flood(cells: PackedByteArray, x: int, y: int) -> int:
	return cells[y * 32 + x] + (flood(cells, x - 1, y) if x > 0 else 0)


func flood_fill(cells: PackedByteArray, left: int) -> int:
	if left == 0:
		return cells.size()
	return flood_fill(cells, left - 1) + 1


# A simulation step written through `self.`: elements, a sum, a vector's
# part and an untyped count, in a loop with no call and in one with.
class Swarm:
	extends RefCounted
	var speeds := PackedFloat32Array()
	var heights := PackedFloat32Array()
	var drift := Vector2(0.5, 0.25)
	var energy := 0.0
	var steps = 0
	var trail = PackedFloat32Array()
	var health := 100.0:
		set(value):
			health = maxf(value, 0.0)

	func game_self_members(n: int) -> float:
		self.speeds.resize(1024)
		self.heights.resize(1024)
		self.trail.resize(1024)
		for i in 1024:
			self.speeds[i] = i * 0.5
		for pass_ in range(n / 65536):
			self.step(1024)
		for i in range(n / 128):
			self.settle(i & 1023)
			self.drift.x += 0.5
			self.energy += self.drift.x
			self.steps += 1
			self.trail[i & 1023] += self.drift.x
			self.health -= 0.001
		return self.energy + self.steps + self.trail[7] + self.health

	func step(count: int) -> void:
		for i in count:
			self.speeds[i] = self.speeds[i] * 0.98 + 0.25
			self.heights[i] += self.speeds[i] * 0.016
			self.energy += self.heights[i]

	func settle(i: int) -> void:
		self.heights[i] = 0.0


# The same step of a script without types.
class UntypedSwarm:
	extends RefCounted
	var speeds = PackedFloat32Array()
	var heights = PackedFloat32Array()
	var gravity = -9.8
	var delta = 0.016

	func game_self_untyped(n):
		self.speeds.resize(1024)
		self.heights.resize(1024)
		for pass_ in range(n / 65536):
			self.step(1024)
		return self.heights[7] + self.speeds[9]

	func step(count):
		for i in count:
			self.speeds[i] += self.gravity * self.delta
			self.heights[i] += self.speeds[i] * self.delta


# States and names compared as a state machine compares them: typed
# StringNames and Strings, == and !=, and untyped ones.
func game_names(n: int) -> int:
	var states: Array[StringName] = [&"idle", &"walk", &"run", &"jump"]
	var names: Array[String] = ["pawn", "rook", "mage", "giant"]
	var tags: Array = [&"enemy", &"ally", "loot", "door"]
	var total := 0
	for i in range(n / 16):
		var state := states[i & 3]
		var name := names[(i >> 2) & 3]
		var tag = tags[(i >> 1) & 3]
		if state == &"run":
			total += 1
		elif state != &"idle":
			total += 2
		if name == "mage" or name != names[i & 3]:
			total += 3
		if tag == &"ally" or tag == "door":
			total += 4
	return total


# Constant text passed to helper functions: an item's name, a state's and
# a label's.
func game_text_arguments(n: int) -> int:
	var stock := {"wood": 3, "stone": 5}
	var states: Array[StringName] = [&"idle", &"walk", &"run", &"jump"]
	var total := 0
	for i in range(n / 16):
		total += amount_of(stock, "wood") + amount_of(stock, "stone")
		if in_state(states[i & 3], &"run"):
			total += label_width("score", i & 7)
	return total


func amount_of(stock: Dictionary, item: String) -> int:
	return stock[item]


func in_state(state: StringName, wanted: StringName) -> bool:
	return state == wanted


func label_width(text: String, padding: int) -> int:
	return text.length() * 8 + padding


# The vector, transform and colour maths of a 3D game: points moved by a
# transform and a basis, a box transformed, grid steps with integer
# vectors, and distances, directions and interpolation.
# Hit tests and shapes: a point against grown button rectangles
# (Rect2.grow(), has_point()), a direction turned by orthogonal() and a
# Basis scaled.
func game_shape_methods(n: int) -> float:
	var buttons: Array[Rect2] = []
	for i in 16:
		buttons.append(Rect2(i * 40.0, (i % 4) * 30.0, 36.0, 26.0))
	var basis := Basis.IDENTITY
	var direction := Vector2(1.0, 0.25)
	var hits := 0
	var total := 0.0
	for i in n / 64:
		var point := Vector2(float(i % 640), float(i % 120))
		for button: Rect2 in buttons:
			if button.grow(2.0).has_point(point):
				hits += 1
		direction = direction.orthogonal()
		total += direction.x
		basis = basis.scaled(Vector3(1.0, 1.0001, 1.0))
	return hits + total + basis.y.y


func game_vectors(n: int) -> float:
	var transform := Transform3D(Basis(Vector3(0.8, 0.1, 0), Vector3(-0.1, 0.9, 0.2), Vector3(0, -0.2, 1.1)), Vector3(1, 2, 3))
	var basis := transform.basis
	var box := AABB(Vector3(-1, -1, -1), Vector3(2, 2, 2))
	var cell := Vector2i(3, 4)
	var step := Vector2i(1, -1)
	var point := Vector3(0.5, 0.25, -0.75)
	var target := Vector3(10, 0, 5)
	var tint := Color(0.9, 0.8, 0.7)
	var fade := Color(0.2, 0.3, 0.4, 0.5)
	var total := 0.0
	for i in range(n / 32):
		var p := transform * point
		var q := basis * p
		var moved := transform * box
		cell = cell + step
		if cell == Vector2i(10, -3):
			cell = Vector2i(3, 4)
		var dir := q.direction_to(target)
		point = point.lerp(target, 0.001).limit_length(20.0)
		tint = tint * 0.999
		var shown := tint.lerp(fade, 0.25).blend(fade).darkened(0.1)
		total += dir.x + moved.get_center().y + q.distance_to(target) + cell.x + tint.r + q.normalized().z + shown.get_luminance()
	return total


func game_ui(n: int) -> int:
	var label := Label.new()
	var holder := Node.new()
	var child := Node.new()
	child.name = &"Score"
	holder.add_child(child)
	holder.set_meta(&"level", 3)
	var path := NodePath("Score")
	var captions: Array[String] = ["Ready", "Go", "Paused", "Game over"]
	var total := 0
	for i in range(n / 64):
		var caption := captions[i & 3]
		label.text = caption
		total += label.text.length()
		if holder.has_node(path) and holder.has_meta(&"level"):
			total += 1
		if child.name == &"Score":
			total += 1
	label.free()
	holder.free()
	return total


# Targets checked before use, as games check theirs: new objects each wave,
# held once by a typed array, copied into a local, tested with
# is_instance_valid(), is_class() and is_instance_of(), and read.
func game_validity(n: int) -> int:
	var total := 0
	var targets: Array[Piece] = []
	for wave in range(n / 4096):
		targets.clear()
		for i in range(64):
			var piece := Piece.new()
			piece.health = i + wave
			targets.append(piece)
		for i in range(512):
			var target := targets[i & 63]
			if is_instance_valid(target) and target.is_class("RefCounted") and is_instance_of(target, Piece):
				total += target.health
	return total


# Objects compared, as games pick and skip targets: typed pieces against
# the chosen one, nodes against each other and self, an untyped value.
func game_object_compare(n: int) -> int:
	var pieces: Array[Piece] = []
	for i in 16:
		pieces.append(Piece.new())
	var holder := Node.new()
	var nodes: Array[Node] = []
	for i in 8:
		var child := Node.new()
		holder.add_child(child)
		nodes.append(child)
	var total := 0
	for i in range(n / 16):
		var chosen := pieces[i & 15]
		var other := pieces[(i * 7) & 15]
		if chosen == other:
			total += 1
		var node := nodes[i & 7]
		if node != nodes[(i * 3) & 7]:
			total += 2
		var untyped = other
		if untyped == chosen:
			total += 4
		if node == self:
			total += 8
	holder.free()
	return total


# An inventory with String keys: counts read, written and tested.
func dict_string_keys(n: int) -> int:
	var items := ["sword", "shield", "potion", "arrow", "gem", "key", "map", "rope"]
	var inventory := {}
	var total := 0
	for i in range(n / 32):
		var item: String = items[i & 7]
		inventory[item] = inventory.get(item, 0) + 1
		if inventory.has("gem"):
			total += inventory["gem"]
	return total + inventory.size()


# States and their timers with StringName keys.
func dict_name_keys(n: int) -> float:
	var timers := {&"idle": 0.0, &"walk": 0.0, &"run": 0.0, &"jump": 0.0}
	var states: Array[StringName] = [&"idle", &"walk", &"run", &"jump"]
	var total := 0.0
	for i in range(n / 32):
		var state := states[i & 3]
		timers[state] += 0.016
		total += timers[&"run"]
	return total


# A typed Dictionary[String, int]: the same reads, writes and tests.
func dict_typed(n: int) -> int:
	var items: Array[String] = ["sword", "shield", "potion", "arrow", "gem", "key", "map", "rope"]
	var inventory: Dictionary[String, int] = {}
	var total := 0
	for i in range(n / 32):
		var item := items[i & 7]
		inventory[item] = inventory.get(item, 0) + 1
		if inventory.has("gem"):
			total += inventory["gem"]
	return total + inventory.size()


# Keys and values of an int-keyed Dictionary walked, and its size.
func dict_iterate(n: int) -> int:
	var scores := {}
	for i in 64:
		scores[i] = i * 3
	var total := 0
	for round in range(n / 2048):
		for key in scores:
			total += key + scores[key]
		for value in scores.values():
			total += value
		total += scores.size()
	return total


# Objects of a class hierarchy, as a game's units: `is` tests that pass for
# a subclass and fail for another class, typed assignments, a typed
# parameter of the base class given subclasses, and `as`.
func game_hierarchy(n: int) -> int:
	var units: Array = [Archer.new(), Soldier.new(), Unit.new(), Archer.new(), PieceDef.new()]
	var total := 0
	for i in range(n / 16):
		var unit = units[i % 5]
		if unit is Soldier:
			var soldier: Soldier = unit
			total += soldier.rank + strength(soldier)
		elif unit is Unit:
			total += strength(unit)
		var archer := unit as Archer
		if archer != null:
			total += archer.arrows
	return total


func strength(unit: Unit) -> int:
	return unit.power


# Dictionary.get() with an empty Array or Dictionary as the default, the key
# found half the time.
func dict_get_default(n: int) -> int:
	var lists := {}
	for k in 32:
		lists[k] = [k, k] if k % 2 == 0 else [k]
	var rows := {&"a": {1: 2}}
	var total := 0
	for i in range(n / 16):
		var items: Array = lists.get(i & 63, [])
		total += items.size()
		var row: Dictionary = rows.get(&"a" if i & 1 else &"b", {})
		total += row.size()
	return total


# Untyped code on containers: an Array indexed by an untyped value, a
# Dictionary with String keys read with get() and has() through an untyped
# value, and values compared with null.
func untyped_containers(n: int) -> int:
	var grid = []
	for i in 64:
		grid.append(i)
	var names = {}
	for i in 16:
		names["unit_%d" % i] = i
	var keys = names.keys()
	keys.append("missing")
	var slots = [null, self, null, self, null]
	var total = 0
	for i in range(n / 16):
		var index = i % 64
		grid[index] = grid[index] + 1
		var key = keys[i % 17]
		if names.has(key):
			total += names.get(key, 0)
		if slots[i % 5] != null:
			total += 1
	return total + grid[7]


# Engine properties of an object with a script, read and written by name
# through an untyped reference, as untyped code, tweens and animation
# tracks reach them: Object.get() and set() ask the script instance first,
# which misses and leaves them to the engine class.
func script_engine_props(n: int) -> float:
	var ship = Ship.new()
	var total := 0.0
	for i in range(n / 16):
		ship.rotation = float(i & 7)
		total += ship.rotation
	ship.free()
	return total


# Engine methods that return objects, as game code walks its scene: a
# child by index, its parent, a node by path and the scene tree.
func engine_object_calls(n: int) -> int:
	var holder := Node.new()
	for i in 8:
		var child := Node.new()
		child.name = "C%d" % i
		holder.add_child(child)
	var path := NodePath("C3")
	var total := 0
	for i in range(n / 32):
		var child := holder.get_child(i & 7)
		if child.get_parent() == holder:
			total += 1
		if holder.get_node(path) != null:
			total += 1
		if get_tree() != null:
			total += 1
	holder.free()
	return total


# Autoloads read by name, as games read their settings and managers.
func game_autoloads(n: int) -> float:
	var total := 0.0
	for i in range(n / 16):
		total += Config.scale * Config.speed
		if Config.enabled:
			total += 1.0
	return total


# A scripted scene instantiated, used and freed; then objects of a script's
# own class that made a Callable of one of their methods, copied around.
func game_spawn(n: int) -> int:
	var total := 0
	for i in range(n / 2048):
		var node: SpawnedNode = Spawned.instantiate()
		total += node.hit(1)
		node.free()
	var tokens: Array[Token] = []
	for i in 64:
		var token := Token.new()
		token.value = i
		var ping := token.callback()
		total += ping.call()
		tokens.append(token)
	for i in range(n / 16):
		var token := tokens[i & 63]
		var other := token
		total += other.value
	return total


# Typed Array and Dictionary literals built in a loop, as a game's AI builds
# its lists of moves and squares.
func game_typed_literals(n: int) -> int:
	var total := 0
	for i in range(n / 64):
		var hits: Array[Vector2i] = []
		hits.append(Vector2i(i, 1))
		var dirs: Array[int] = [1, 2, i & 7]
		var seen: Dictionary[int, bool] = {}
		seen[i & 3] = true
		total += hits.size() + dirs[2] + seen.size()
	return total


# Loops into typed variables over typed Arrays and a packed array, and a
# loop over an untyped value holding an Array.
func game_typed_loops(n: int) -> int:
	var squares: Array[Vector2i] = []
	var ints: Array[int] = []
	var points := PackedVector2Array()
	var untyped = []
	for i in 32:
		squares.append(Vector2i(i, -i))
		ints.append(i * 3)
		points.append(Vector2(i, 1))
		untyped.append(i)
	var total := 0
	for round in range(n / 512):
		for square: Vector2i in squares:
			total += square.x
		for k: int in ints:
			total += k
		for point: Vector2 in points:
			total += int(point.x)
		for x in untyped:
			total += x
	return total


# The utility functions compiled code leaves to the engine, and an int
# passed for a float parameter.
func game_utilities(n: int) -> float:
	var total := 0.0
	for i in range(n / 8):
		var f := float(i & 255)
		total += sqrt(f) + deg_to_rad(f) + smoothstep(0.0, 255.0, f) + maxf(i & 3, 1.0)
		if is_equal_approx(f, 3.0):
			total += 1.0
		total = wrapf(total, -1000.0, 1000.0)
	return total


# A lambda called through its Callable.
func game_callables(n: int) -> int:
	var add_one := func(x: int) -> int: return x + 1
	var total := 0
	for i in range(n / 16):
		total = add_one.call(total) & 0xFFFF
	return total


# `as` on untyped values, str() of an int and Dictionary.size().
func game_casts(n: int) -> int:
	var nodes: Array = [Node2D.new(), Node.new(), Sprite2D.new()]
	var counts := { 1: 2, 3: 4 }
	var total := 0
	for i in range(n / 32):
		var node := nodes[i % 3] as Node2D
		if node != null:
			total += 1
		total += str(i & 15).length() + counts.size()
	for node: Node in nodes:
		node.free()
	return total


# A coroutine called where it does not suspend, as event handlers that only
# sometimes wait are.
func game_coroutines(n: int) -> int:
	var total := 0
	for i in range(n / 16):
		total += await maybe_wait(i & 7, false)
	return total


func maybe_wait(value: int, wait: bool) -> int:
	if wait:
		await get_tree().process_frame
	return value * 2


# A scripted node duplicated, which lists its script's properties.
func game_duplicate(n: int) -> int:
	var original: SpawnedNode = Spawned.instantiate()
	original.hp = 7
	var total := 0
	for i in range(n / 2048):
		var copy: SpawnedNode = original.duplicate()
		total += copy.hp
		copy.free()
	original.free()
	return total


# Lambdas made in a loop, without and with captures, and passed to the
# Array methods that call them for each element.
func game_lambdas(n: int) -> int:
	var values: Array[int] = [5, 3, 8, 1, 9, 2, 7, 4]
	var total := 0
	for i in range(n / 512):
		var limit := i & 7
		var small := values.filter(func(v: int) -> bool: return v < limit)
		var doubled := values.map(func(v: int) -> int: return v * 2)
		if values.any(func(v: int) -> bool: return v == limit):
			total += 1
		var sorted := values.duplicate()
		sorted.sort_custom(func(a: int, b: int) -> bool: return a > b)
		total += small.size() + int(doubled[i & 7]) + sorted[0]
	return total


# A lambda that reads its object's members, called through its Callable.
func game_self_lambdas(n: int) -> int:
	var add_bonus := func(x: int) -> int: return (x + bonus + counter) & 0xFFFF
	var total := 0
	for i in range(n / 16):
		total = add_bonus.call(total)
	return total


# The utility functions that take Variants, with typed and untyped values.
func game_variant_utilities(n: int) -> float:
	var total := 0.0
	var untyped = 0.5
	for i in range(n / 32):
		var f := float(i & 255)
		total += max(f, 3.0) + min(f, 100.0) + clamp(f, 10.0, 200.0)
		total += lerp(0.0, f, 0.25) + abs(f - 128.0) + sign(f - 64.0)
		untyped = clamp(untyped + 0.25, 0.0, 8.0)
		total += max(untyped, 1) + roundi(untyped)
		total = fmod(total, 100000.0)
	return total


# Engine methods taking or returning Variants and typed arrays: metadata,
# a ConfigFile, Object.get() and get_children().
func engine_variant_args(n: int) -> int:
	var node := Node2D.new()
	for i in 3:
		node.add_child(Node.new())
	var config := ConfigFile.new()
	var total := 0
	for i in range(n / 64):
		node.set_meta(&"hits", i & 15)
		total += node.get_meta(&"hits")
		config.set_value("game", "level", i & 7)
		total += config.get_value("game", "level", 0)
		total += int(node.get("visible"))
		total += node.get_children().size()
	node.free()
	return total


# A coroutine suspended on a signal and resumed by it, as event handlers
# waiting for a reply are.
func game_await(n: int) -> int:
	var total := [0]
	for i in range(n / 256):
		wait_for_ping(total)
		pinged.emit(i & 7)
	return total[0]


func wait_for_ping(total: Array) -> void:
	var value: int = await pinged
	total[0] += value


# `self` passed to a helper and to an engine method, and a method and a
# signal used as values, as code connecting signals does.
func game_self_args(n: int) -> int:
	var total := 0
	for i in range(n / 64):
		total += node_depth(self)
		if is_ancestor_of(self):
			total += 1
		var callback := wait_for_ping
		var signal_value := pinged
		total += int(callback.is_valid()) + int(signal_value.is_null())
	return total


func node_depth(node: Node) -> int:
	return node.get_index() + 1


# Members of a script-typed object and of a scripted node read over several
# lines and branches, as AI code reads a piece's fields.
func game_member_lines(n: int, pieces: Array[Piece]) -> int:
	var ship := Ship.new()
	var total := 0
	for i in range(n / 32):
		var p := pieces[i & 63]
		var at := p.square
		if p.health > 12:
			continue
		var reach := p.def.move_range
		if absi(at.x - 3) + absi(at.y - 3) > reach:
			total += p.id
		else:
			total += p.health + p.def.side
		total += int(p.worth) + p.id
		ship.fuel = float(i & 15)
		if ship.fuel > 7.0:
			total += int(ship.fuel)
		total += int(ship.MAX_FUEL - ship.fuel)
	ship.free()
	return total


# Untyped values: operators with literals, fields, engine properties set
# from them, vectors built from them, and calls given them.
func game_untyped_values(n: int, pieces: Array[Piece]) -> float:
	var node := Node2D.new()
	var counts := { 0: 0, 1: 0, 2: 0 }
	var colour := Color(0.5, 0.25, 1.0)
	var total := 0.0
	for i in range(n / 64):
		var v = float(i & 31)
		var at = Vector2(v, 2.0)
		total += v * 0.5 + (1.0 if v == 3.0 else 0.0)
		counts[i % 3] += 1
		total += at.x + at.y
		node.position = at
		var built := Vector2(v, v) + Vector2(Vector2i(i & 3, 1))
		var tinted := Color(colour, 0.5)
		total += built.x + tinted.a + node.position.distance_to(at)
		var p = pieces[i & 63]
		if is_near(p, Vector2i(3, 3)):
			total += 1.0
		var scratch: Array = []
		scratch.append(v)
		total += scratch.size()
	node.free()
	return total + counts[1]


# Members holding objects and typed arrays set directly, a typed member set
# by name, objects made through an untyped class, and a method a subclass
# overrides called through the base class.
func game_setters(n: int, pieces: Array[Piece]) -> int:
	var setup := Setup.new()
	var shapes: Array[Shape] = [Shape.new(), Square.new()]
	var squares: Array[Vector2i] = [Vector2i.ONE]
	var made_by = PieceDef
	var total := 0
	for i in range(n / 64):
		setup.def = pieces[i & 63].def
		setup.squares = squares
		setup.set("health", i & 7)
		total += setup.def.move_range + setup.squares.size() + setup.health
		total += shapes[i & 1].area()
		if (i & 255) == 0:
			total += made_by.new().health
	return total


# Objects of the script's own classes made and dropped, as a game makes
# its pieces, moves and nodes: a RefCounted one and a Node one, freed.
func game_instances(n: int) -> int:
	var total := 0
	for i in range(n / 64):
		var token := Token.new()
		token.value = i
		total += token.ping()
	for i in range(n / 256):
		var ship := Ship.new()
		total += int(ship.fuel)
		ship.free()
	return total


# A class held in a variable, as code choosing what to make does: its
# static functions and new() called through it.
func game_script_values(n: int) -> int:
	var token_class = Token
	var total := 0
	for i in range(n / 16):
		total += token_class.doubled(i)
	for i in range(n / 256):
		var plain: Token = token_class.new()
		total += plain.value
	return total


# Constants Godot folds from math functions and `**` (cos(PI / 8),
# pow(2.0, 0.5), 2 ** 10), which compiled code computes on the device.
func game_folded_constants(n: int) -> float:
	var total := 0.0
	var point := Vector2(1.0, 0.0)
	for i in range(n):
		var f := float(i & 1023)
		total += f * SLOPE + cos(PI / 8) * f - pow(2.0, 0.5) + (i & 7) * 2 ** 10
		if i & 63 == 0:
			point = SPIN * point
	return total + point.x


# Integer division and modulo by `**` constants, which compiled code
# computes once on the device: a grid's cells and pages of 2 ** n.
func game_folded_divisors(n: int) -> int:
	var total := 0
	for i in range(n):
		total += i / 2 ** 10 + i % 2 ** 6
	return total


# Engine methods given only some arguments: look_at()'s up vector and
# tr()'s context left to their defaults, as 3D and UI code calls them.
func engine_defaults(n: int) -> int:
	var node := Node3D.new()
	add_child(node)
	var total := 0
	for i in range(n / 64):
		node.look_at(Vector3(i % 7 + 1, 1, 2))
		total += tr("bench").length()
	node.free()
	return total


# Engine methods and properties returning a packed array, an Array, a
# NodePath or a Dictionary, as code reading a shape's points and polygons,
# a node path and a match's groups does.
func engine_heap_results(n: int) -> int:
	var line := Line2D.new()
	line.points = PackedVector2Array([Vector2.ZERO, Vector2.ONE])
	var shape := Polygon2D.new()
	shape.polygons = [PackedInt32Array([0, 1, 2])]
	var remote := RemoteTransform2D.new()
	remote.remote_path = NodePath("../Target")
	var pattern := RegEx.create_from_string("(?<word>[a-z]+)")
	var found := pattern.search("text")
	var total := 0
	for i in range(n / 16):
		var points := line.points
		total += points.size()
		var polygons = shape.polygons
		total += polygons.size()
		var path := remote.remote_path
		total += path.get_name_count()
		var names := found.get_names()
		total += names.size()
	line.free()
	shape.free()
	remote.free()
	return total


func stored_packed() -> PackedInt32Array:
	return packed_store


func game_packed_temporaries(n: int) -> int:
	var total := 0
	packed_store = PackedInt32Array()
	for i in n / 20:
		total += stored_packed().size()
		packed_store.append(i)
		if packed_store.size() >= 2000:
			packed_store = PackedInt32Array()
	return total


func game_typed_checks(n: int, pieces: Array[Piece]) -> int:
	var others: Array[Piece] = pieces.slice(0, 8)
	var total := 0
	for i in range(n / 16):
		var side: Array[Piece] = pieces if i & 1 else others
		total += side.size()
	return total


func game_scripted_props(n: int) -> float:
	var ship: Node2D = Ship.new()
	var total := 0.0
	for i in range(n / 16):
		ship.position = Vector2(i & 7, 1.0)
		ship.rotation = float(i & 3)
		total += ship.position.x + ship.rotation
	ship.free()
	return total


# The primes up to `limit` by a segmented sieve of Eratosthenes, as a
# user wrote it to compare GDNC with C++: the small primes in a packed
# array, each segment a PackedByteArray crossed off and counted.
func game_sieve(limit: int) -> int:
	var root := int(sqrt(float(limit))) + 1
	var small := PackedByteArray()
	small.resize(root + 1)
	small.fill(1)
	var primes := PackedInt64Array()
	for i in range(2, root + 1):
		if small[i] == 1:
			primes.append(i)
			var j := i * i
			while j <= root:
				small[j] = 0
				j += i
	var count := 0
	var segment_size := 32768
	var segment := PackedByteArray()
	segment.resize(segment_size)
	var low := 0
	while low <= limit:
		var high := mini(low + segment_size - 1, limit)
		segment.fill(1)
		for p in primes:
			var j := maxi(p * p, (low + p - 1) / p * p)
			while j <= high:
				segment[j - low] = 0
				j += p
		for i in range(maxi(low, 2), high + 1):
			if segment[i - low] == 1:
				count += 1
		low += segment_size
	return count


# The same count as a textbook segmented sieve is often written, the way a
# user first measured GDNC against C++: the marks in an Array[bool], segments
# of √limit, the small primes and the count in members, and each segment's
# first multiple found through floori(). Counts the primes below `limit`.
func game_sieve_array(limit: int) -> int:
	sieve_primes.clear()
	sieve_count = 0
	var size := floori(sqrt(limit)) + 1
	var marks: Array[bool] = []
	marks.resize(size)
	marks.fill(true)
	for p in range(2, size):
		if marks[p]:
			sieve_primes.append(p)
			sieve_count += 1
			for m in range(p * p, size, p):
				marks[m] = false
	var low := size
	var high := 2 * size
	while low < limit:
		if high > limit:
			high = limit
		marks.fill(true)
		for i in range(sieve_primes.size()):
			var start := int(floori(low / sieve_primes[i]) * sieve_primes[i])
			if start < low:
				start += sieve_primes[i]
			for m in range(start, high, sieve_primes[i]):
				marks[m - low] = false
		for n in range(low, high):
			if marks[n - low]:
				sieve_count += 1
		low += size
		high += size
	return sieve_count


# game_sieve written without types, as much GDScript is: the packed arrays
# and numbers in untyped variables, the small primes in an untyped Array.
func game_sieve_untyped(limit):
	var root = int(sqrt(float(limit))) + 1
	var small = PackedByteArray()
	small.resize(root + 1)
	small.fill(1)
	var primes = []
	for i in range(2, root + 1):
		if small[i] == 1:
			primes.append(i)
			var j = i * i
			while j <= root:
				small[j] = 0
				j += i
	var count = 0
	var segment_size = 32768
	var segment = PackedByteArray()
	segment.resize(segment_size)
	var low = 0
	while low <= limit:
		var high = mini(low + segment_size - 1, limit)
		segment.fill(1)
		for p in primes:
			var j = maxi(p * p, (low + p - 1) / p * p)
			while j <= high:
				segment[j - low] = 0
				j += p
		for i in range(maxi(low, 2), high + 1):
			if segment[i - low] == 1:
				count += 1
		low += segment_size
	return count



# An audio filter as untyped code often writes one: untyped values in a
# typed buffer, untyped locals declared in the loop body (GDScript clears
# them at the end of each pass).
func game_untyped_filter(n):
	var samples := PackedFloat32Array()
	samples.resize(n / 16)
	var phase = 0.0
	for i in samples.size():
		samples[i] = phase
		phase += 0.37
		if phase > 1.0:
			phase -= 2.0
	var lp = 0.0
	var peak = 0.0
	for _pass in 8:
		for i in samples.size():
			var x = samples[i]
			lp += (x - lp) * 0.06
			var level = absf(lp)
			if level > peak:
				peak = level
	return peak


# Game state kept in range as untyped code often writes it: clamp(),
# lerp(), max() and min() of untyped locals each frame.
func game_untyped_clamps():
	var frames = 250000
	var health = 100.0
	var speed = 0.0
	var score = 0
	var combo = 0
	for frame in frames:
		var damage = (frame % 7) * 1.5
		health = clamp(health - damage + 4.5, 0.0, 100.0)
		speed = lerp(speed, 12.0, 0.1)
		var bonus = max(frame % 5, 1)
		combo = min(combo + bonus, 40)
		if frame % 64 == 0:
			combo = 0
		var blend = clamp(speed / 12.0, 0.0, 1.0)
		score += combo + int(blend * 3.0)
	return score + int(health)


# Utility functions of ints and floats called with untyped values, as
# untyped code often calls them: elements of an untyped Array given to
# absi(), mini(), absf(), sqrt(), lerpf() and floori().
func game_untyped_int_utilities(n):
	var samples = [3, -7, 12, 0, 25, -1, 8, 40, 2.5, -0.75]
	var total = 0
	var drift = 0.0
	for i in range(n / 16):
		var s = samples[i % 10]
		total = clampi(total + absi(s), -1000, 1000) - mini(s, 5)
		drift = lerpf(drift, sqrt(absf(s)), 0.25) + floori(s) * 0.01
	return total + floori(drift)


# Movement as untyped code often writes it: vector locals stepped,
# steered and bounded each frame, their members read and written (an int
# into a float member too), their methods called.
func game_untyped_vectors():
	var frames = 200000
	var position = Vector2(10, 20)
	var velocity = Vector2.ZERO
	var target = Vector2(300, 200)
	var travelled = 0.0
	var bounces = 0
	for frame in frames:
		var to_target = target - position
		var steer = to_target.normalized() * 0.5
		velocity = (velocity + steer) * 0.98
		var step = velocity.length()
		if step > 8.0:
			velocity = velocity.limit_length(8.0)
		position += velocity
		travelled += step
		if position.x < 0 or position.x > 640:
			velocity.x = -velocity.x
			bounces += 1
		if position.y > 480:
			position.y = 480
			velocity.y = 0
		if frame % 1000 == 0:
			target = Vector2(frame % 640, (frame * 7) % 480)
	return int(travelled) + bounces + int(position.x + position.y)


# Loops over untyped counts, indexing a typed buffer with the untyped
# loop variable.
func game_untyped_counts(n):
	var size = 1024
	var cells := PackedInt32Array()
	cells.resize(size)
	var rounds = 1000
	var total = 0
	for r in rounds:
		for i in size:
			var value = cells[i] + i + r
			cells[i] = value & 1023
			total += value
	return total


# len() of untyped Arrays, Strings, Dictionaries and packed arrays, as loops
# bounded by a container's length call it.
func untyped_len(n):
	var items = [1, 2, 3]
	var text = "hello"
	var table = {"a": 1}
	var bytes = PackedByteArray([1, 2])
	var total = 0
	for i in n / 4:
		total += len(items) + len(text) + len(table) + len(bytes)
	return total


# Untyped loops over packed arrays and a String, as untyped code walks its
# samples, ids, names and text: each element read into the loop variable.
func game_untyped_packed_loops(n):
	var samples = PackedFloat32Array()
	var ids = PackedInt32Array()
	var names = PackedStringArray()
	for i in 256:
		samples.append(sin(i * 0.1))
		ids.append(i * 7 % 100)
		names.append("unit_%d" % (i % 10))
	var text = "the quick brown fox jumps over the lazy dog "
	var total = 0.0
	var count = 0
	for round in n / 1024:
		for sample in samples:
			total += sample
		for id in ids:
			if id > 50:
				count += 1
		for name in names:
			if name == "unit_3":
				count += 1
		for character in text:
			if character == " ":
				count += 1
	return int(total) + count


func game_counts_after_if(n: int, limit) -> int:
	var health = PackedInt32Array()
	health.resize(1000)
	health.fill(3)
	var total := 0
	for i in range(n / 2000):
		var wave = i
		if wave > limit:
			total += 1
		for j in range(1000):
			if health[j] > 2:
				total += 1
	return total


# One override can suspend. Calls to the ordinary implementations should
# still use their native entry points.
class Score:
	func points(value: int) -> int:
		return value + 1


class DoubleScore extends Score:
	func points(value: int) -> int:
		return value * 2


class WaitingScore extends Score:
	signal resumed

	func points(value: int) -> int:
		if value < 0:
			await resumed
		return value


func mixed_overrides(n: int) -> int:
	var scores: Array[Score] = [Score.new(), DoubleScore.new()]
	var total := 0
	for i in range(n / 8):
		total += scores[i & 1].points(i)
	return total


# A leaf between member reads cannot free the piece or replace its script.
func member_leaf(n: int) -> int:
	var piece := Piece.new()
	piece.health = 7
	var total := 0
	for i in range(n / 8):
		total += piece.health + add(i, 1) + piece.id
	return total


func packed_argument(n: int) -> int:
	var values := PackedInt32Array([2, 3, 5, 7])
	var total := 0
	for i in range(n / 8):
		total += at_index(values, i & 3)
	return total


func at_index(values: PackedInt32Array, index: int) -> int:
	return values[index]


# A packed argument enters the coroutine frame even on the immediate path.
func coroutine_buffer(n: int) -> int:
	var data := PackedInt32Array([1, 2, 3])
	var total := 0
	for i in range(n / 16):
		total += await read_buffer(data, false)
	return total


func read_buffer(data: PackedInt32Array, wait: bool) -> int:
	if wait:
		await get_tree().process_frame
	return data[1]


# An untyped scratch variable used for a grid index, then for a movement
# cost. Both paths assign a float before the cost is scaled.
func game_dictionary_names(n: int) -> int:
	var items := [{"count": 1, "worth": 3}, {"count": 2, "worth": 5}]
	var total := 0
	for i in range(n / 16):
		var item: Dictionary = items[i & 1]
		item.count = i & 7
		item.worth += 1
		total += item.count * 2 + item.worth
	return total


func game_property_writes(n: int) -> float:
	var node := Node2D.new()
	write_properties(node, n)
	var total := node.rotation + node.z_index
	node.free()
	return total


func write_properties(node, n: int) -> void:
	for i in range(n / 32):
		node.rotation = i * 0.001
		node.z_index = i & 7
		node.visible = true


func game_type_tests(n: int) -> int:
	var nodes: Array[Node] = [Node2D.new(), Ship.new(), Label.new(), Node.new()]
	var total := 0
	for i in range(n / 32):
		var node := nodes[i & 3]
		if node is Ship:
			total += 1
		elif node is CanvasItem:
			total += 2
		var control := node as Control
		if control != null:
			total += 4
	for node in nodes:
		node.free()
	return total


func game_choices(n: int) -> int:
	var actions := ["move", "jump", "fire", "wait"]
	var found := 0
	for i in range(n / 32):
		var action: String = actions[i & 3]
		if i & 7 in [1, 2, 5]:
			found += 1
		if action in ["jump", "fire"]:
			found += 2
		if action not in ["move", "wait", "idle"]:
			found += 1
	return found


func game_characters(n: int) -> int:
	var line := "#..#...o..##..x.#..o....#...x..#"
	var found := 0
	for i in range(n / 32):
		if line[i & 31] == "#":
			found += 1
		var letter := line[-1 - (i & 15)]
		if letter == "o" or letter == "x":
			found += 2
	return found


func game_packed_copies(n: int) -> float:
	var outline := PackedVector2Array()
	outline.resize(1000)
	outline.fill(Vector2(1.0, 2.0))
	var total := 0.0
	for turn in range(n / 1000):
		var px := outline.duplicate()
		for i: int in px.size():
			px[i] *= 1.5
		total += px[turn % 1000].x
	return total


func game_mixed_names(n: int) -> int:
	var names: Array[StringName] = [&"door", &"chest", &"lever", &"lamp"]
	var ids := ["door", &"chest", "lever", &"lamp"]
	var total := 0
	for i in range(n / 16):
		var name := names[i & 3]
		if name == "door" or name == "lever":
			total += 1
		var id = ids[(i >> 2) & 3]
		if id == &"door":
			total += 2
		elif id != "chest":
			total += 3
	return total


func game_untyped_negation(n: int, wall, speed):
	var place = 0.0
	var bounces = 0
	for i in range(n):
		place += speed
		if place > wall:
			speed = -speed
			bounces += 1
		elif place < -wall:
			speed = -speed
			bounces += 1
	return bounces


func game_packed_maths(n: int) -> float:
	var heat := PackedFloat32Array()
	var wind := PackedFloat32Array()
	var health := PackedInt32Array()
	for i in 1024:
		heat.append(i % 9)
		wind.append(sin(i))
		health.append(i % 100 + 50)
	for turn in range(n / 16384):
		for i in range(1024):
			heat[i] = clampf(heat[i] - absf(wind[i]) * 0.1, 0.0, 9.0)
		for i in range(1024):
			wind[i] = sqrt(maxf(heat[i], 0.25)) / 3.0
		for i in range(1024):
			health[i] = maxi(health[i] - 3, 10)
	return heat[700] + wind[701] + health[702]


func game_packed_colors(n: int) -> float:
	var colors := PackedColorArray()
	for i in 512:
		colors.append(Color(i / 512.0, 0.5, 1.0 - i / 512.0))
	var light := 0.0
	for turn in range(n / 4096):
		for i in range(512):
			colors[i] = colors[i] * 0.98 + Color(0.01, 0.005, 0.0)
		for i in range(512):
			var c := colors[i]
			colors[i] = Color(c.r * 0.5 + c.g * 0.5, c.g, c.b, 1.0)
		light += colors[turn & 511].r
	return light


# Variables whose setter tells the rest of the game (health, a score), read
# by other scripts far more often than set.
func game_watched_values(n: int) -> int:
	var fighters: Array[Fighter] = []
	for i in 64:
		var fighter := Fighter.new()
		fighter.health = i
		fighters.append(fighter)
	var total := 0
	for i in range(n / 32):
		var fighter: Fighter = fighters[i & 63]
		if fighter.health > 10 and fighter.speed < 9.0:
			total += fighter.health
		if (i & 15) == 0:
			fighter.health = (i >> 4) & 63
	return total


func game_packed_search(n: int) -> int:
	var team := PackedInt32Array([3, 14, 15, 92, 65])
	var owned := PackedInt32Array()
	var visited := PackedInt64Array()
	for i in 200:
		owned.append(i * 7 % 1000)
		visited.append(i * i)
	var found := 0
	for i in range(n / 16):
		var id := i % 100
		if id in team:
			found += 1
		if id in owned:
			found += 1
		if id in visited:
			found += 1
	return found


func game_text_tests(n: int) -> int:
	var paths: Array[String] = ["res://items/sword.tres", "res://maps/cave.tscn", "user://save.json", "/give gold 10"]
	var states: Array[StringName] = [&"attack_light", &"idle", &"", &"attack_heavy"]
	var found := 0
	for i in range(n / 32):
		var path := paths[i & 3]
		if path.begins_with("res://"):
			found += 1
		if path.ends_with(".tscn"):
			found += 2
		if path.begins_with("/"):
			found += 3
		var state := states[i & 3]
		if not state.is_empty():
			found += 1
		if state.begins_with("attack_"):
			found += 1
	return found


func game_array_reads(n: int) -> int:
	var queue: Array[int] = [3, 14, 15, 92, 65, 35, 89, 79]
	var tags: Array[StringName] = [&"enemy", &"flying", &"boss"]
	var words := ["sword", "shield", "potion"]
	var targets := [self, get_tree().root]
	var found := 0
	for i in range(n / 32):
		var first: int = queue.front()
		var last: int = queue.back()
		found += first + last
		if queue.has(i & 63):
			found += 1
		if tags.has(&"boss"):
			found += 1
		found += words.find("potion")
		if targets.has(self):
			found += 1
	return found


func game_text_formats(n: int) -> int:
	var player := "Player"
	var length := 0
	for i in range(n / 64):
		var clock := "%02d:%02d" % [i / 60 % 60, i % 60]
		var score := "%s: %d/%d" % [player, i % 90, 90]
		var label := "Wave %s" % player
		length += clock.length() + score.length() + label.length()
	return length


func game_loads(n: int) -> int:
	var total := 0
	for i in range(n / 400):
		var scene := load("res://spawned.tscn") as PackedScene
		if scene != null:
			total += 1
	return total


func game_local_branches(n: int) -> float:
	var total := 0.0
	var value = 0
	for i in range(n / 16):
		value = i & 255
		if value < 64:
			value = i * 0.125
		else:
			value = i * 0.25
		var cost = value
		total += cost * 0.5 + 1.0
	return total
