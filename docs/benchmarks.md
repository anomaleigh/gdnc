# Benchmarks

How much faster a GDNC-compiled game runs than the same game interpreted,
measured on what players run: release exports (requirements.md §6.6).

## Latest: release exports

Written by `python3 tools/bench.py --runs 9 --write docs/benchmarks.md`.

By category (§6.6):

- **Typed maths** (typed_int, typed_float, typed_calls, vector_math,
  indexing, typed_builtin): 2.2–17× faster than the interpreter.
- **Untyped logic** (untyped_logic, dynamic_calls, untyped_containers):
  3.2–4.9× faster. In release builds a call by name on an object with a
  compiled script calls its method directly (dynamic_calls).
- **Signals into script methods** (signal_dispatch): 2.2× faster.
- **Engine-heavy code** (node_properties, engine_calls): 1.2–1.8× faster.
  Engine properties are read and written through their getters and
  setters directly where that is exactly what the lookup by name would do
  (no `_get`/`_set` on the object's script), and release builds call
  engine methods without re-validating the object, as the interpreter's
  release build does. Most of the remaining time is in the engine itself.
  Engine properties of an object whose own script is compiled
  (script_engine_props) are 1.2× faster: the lookup by name has to go
  through the script first, as the interpreter's does. Reached through a
  variable of their engine class (game_scripted_props), 2.1× faster.
- **Game-shaped code** (the `game_*` benchmarks: script-typed members and
  calls, copies, typed arrays, conversions, loops, `match`, values built
  from components, helper functions, members by name, Strings, grid
  maths, packed arrays, names compared, 3D maths, user-interface text,
  objects checked for validity, methods through a class hierarchy, a
  packed array kept from a function's result, a typed Array of a script
  class taken from an untyped value): 1.16–52× faster. The least gain is
  where most of the time is the engine's own work: a typed Array taken
  from an untyped value (game_typed_checks, 1.16×), where each assignment
  asks the engine for the Array's element type, user-interface text and
  names passed to and from the engine (game_ui, 1.53×) and Strings copied
  around (game_strings, 2.08×).
- **Dictionaries** (the `dict_*` benchmarks: String, StringName and typed
  keys, iteration): 2.7–2.9× faster. Reads with int, StringName and
  String keys find the entry in the engine's memory, and so do writes to
  a key that is already there; new keys are added by the engine. `get()`
  with a default that is a new Array or Dictionary (dict_get_default) is
  3.8× faster: the default is only built when the key is missing.
- **Common patterns** (engine methods returning objects, autoloads, a
  scripted scene instantiated, typed literals, typed loops, utility
  functions, a lambda called, casts, coroutines, a node duplicated):
  1.16–7.6× faster. The least gain is a scripted node duplicated
  (game_duplicate, 1.16×), mostly the engine's own copying, and typed
  literals built in a loop (game_typed_literals, 1.52×), mostly the
  engine building typed containers.
- **Patterns a second look at the compiled output found** (lambdas made
  and passed to filter() and others, lambdas reading their object's
  members, utility functions taking Variants, engine methods taking or
  returning Variants, an await resumed by a signal, `self` and a method
  used as values, members read over several lines, untyped values,
  members set directly and by name, objects made and dropped, a class held
  in a variable, engine methods given their defaults): 1.06–11× faster.
  The least gain is a coroutine suspended and resumed by a signal
  (game_await, 1.06×), mostly the engine's signal and Callable work, and
  engine methods given their defaults (engine_defaults, 1.28×), mostly the
  engine's own work.
- **Constants Godot folds** (game_folded_constants, game_folded_divisors:
  math functions and `**` of constants): 22–41× faster. Their value can
  depend on the machine, so compiled code computes them once on the
  device, as the interpreter does when it loads the script.
- **A sieve of Eratosthenes** (primes up to 20,000,000 in packed arrays,
  as a user wrote one to compare GDNC with C++): typed (game_sieve)
  11.6× faster, untyped (game_sieve_untyped) 2.4× faster. Untyped, every
  operation checks the types of its values at run time, as GDScript's
  must; typed, the loops are plain machine arithmetic. game_sieve_array,
  the same count written as a textbook segmented sieve often is (marks in
  an `Array[bool]`, segments of √20,000,000, members for the primes and
  the count), is 14× faster, about as fast as game_sieve: a typed local
  array that never leaves its function is held as plain values, bools
  here, where GDScript keeps each mark as a whole Variant and checks every
  write to it (read-only, shared, of type bool).
- **Untyped code** (untyped locals as code often has them: an audio-style
  filter, loops over untyped counts indexing a packed array, game state
  kept in range with `clamp()`, `lerp()`, `max()` and `min()`, movement
  with vector locals; `len()` of untyped values; untyped loops over packed
  arrays and a String): 1.2–50× faster (game_untyped_filter 14.4×,
  game_untyped_counts 27×, game_untyped_clamps 50×, game_untyped_vectors
  5.6×, untyped_len 3.3×). The least gain is untyped loops over packed
  arrays and a String (game_untyped_packed_loops, 1.2×): in loops over
  Strings and PackedStringArrays each element is still a String copied as
  the interpreter copies it.
  An untyped local whose every value has one type (an int, a float, a
  bool, a vector, a Color...) is compiled as if declared with that type,
  wherever GDScript's own rules give the same result.
- **Grit's benchmarks** (the `grit_*` benchmarks, ported unchanged from
  [Grit](https://github.com/DasDarki/grit) with its inputs): 1.02–30×
  faster; `grit_sum_to` is reduced to a formula by the C++ compiler. See
  [the history](benchmarks-history.md#grits-benchmarks-and-what-they-led-to-2026-11-30)
  for a comparison with Grit's published times.
- **Real projects** (`tools/real_projects_check.py`, release exports):
  battle-board's seeded computer-against-computer matches run 5.63× faster
  compiled (the board AI 5.60×, the fight AI 6.24×, the fight simulation
  6.82×).

Machine: Apple M4 (macOS). Godot 4.8.stable, measured 2026-12-12 13:51 GMT.

<!-- release results -->

| Benchmark | Interpreted | Compiled | Speed-up |
| --- | ---: | ---: | ---: |
| typed_int | 61.4 ms | 3.7 ms | 16.72× |
| typed_float | 42.0 ms | 4.9 ms | 8.64× |
| untyped_logic | 79.5 ms | 20.5 ms | 3.87× |
| vector_math | 17.9 ms | 8.3 ms | 2.15× |
| node_properties | 15.8 ms | 8.9 ms | 1.77× |
| engine_calls | 9.2 ms | 7.5 ms | 1.22× |
| typed_builtin | 8.9 ms | 2.5 ms | 3.51× |
| indexing | 30.6 ms | 1.9 ms | 16.24× |
| dynamic_calls | 14.3 ms | 2.9 ms | 4.87× |
| signal_dispatch | 35.8 ms | 16.4 ms | 2.18× |
| typed_calls | 45.2 ms | 2.7 ms | 16.93× |
| game_members | 8.6 ms | 0.5 ms | 16.43× |
| game_copies | 4.5 ms | 1.5 ms | 3.04× |
| game_typed_arrays | 20.6 ms | 0.9 ms | 21.97× |
| game_object_calls | 32.3 ms | 2.8 ms | 11.37× |
| game_conversions | 25.3 ms | 6.8 ms | 3.71× |
| game_loops | 25.2 ms | 5.9 ms | 4.24× |
| game_match | 55.4 ms | 2.3 ms | 23.60× |
| game_values | 22.4 ms | 5.1 ms | 4.42× |
| game_helpers | 131.1 ms | 13.0 ms | 10.10× |
| game_untyped_members | 27.1 ms | 9.2 ms | 2.95× |
| game_strings | 26.0 ms | 12.5 ms | 2.08× |
| game_grid | 19.5 ms | 0.4 ms | 51.86× |
| game_packed | 20.3 ms | 2.1 ms | 9.77× |
| game_names | 26.8 ms | 8.9 ms | 3.00× |
| game_vectors | 12.0 ms | 1.1 ms | 10.86× |
| game_ui | 9.9 ms | 6.5 ms | 1.53× |
| game_validity | 59.5 ms | 23.8 ms | 2.50× |
| game_hierarchy | 36.8 ms | 7.6 ms | 4.84× |
| dict_string_keys | 13.6 ms | 4.8 ms | 2.85× |
| dict_name_keys | 7.3 ms | 2.5 ms | 2.86× |
| dict_typed | 12.6 ms | 4.6 ms | 2.76× |
| dict_iterate | 6.8 ms | 2.5 ms | 2.68× |
| dict_get_default | 46.1 ms | 12.0 ms | 3.83× |
| untyped_containers | 35.8 ms | 11.3 ms | 3.17× |
| script_engine_props | 18.5 ms | 14.9 ms | 1.23× |
| engine_object_calls | 10.6 ms | 5.1 ms | 2.07× |
| game_autoloads | 14.3 ms | 3.7 ms | 3.84× |
| game_spawn | 12.3 ms | 3.0 ms | 4.06× |
| game_typed_literals | 18.6 ms | 12.3 ms | 1.52× |
| game_typed_loops | 10.9 ms | 2.6 ms | 4.20× |
| game_utilities | 28.3 ms | 3.7 ms | 7.59× |
| game_callables | 9.2 ms | 4.1 ms | 2.25× |
| game_casts | 9.6 ms | 4.4 ms | 2.16× |
| game_coroutines | 14.2 ms | 2.9 ms | 4.89× |
| game_duplicate | 9.7 ms | 8.4 ms | 1.16× |
| game_lambdas | 14.2 ms | 7.5 ms | 1.89× |
| game_self_lambdas | 10.4 ms | 4.5 ms | 2.32× |
| game_variant_utilities | 20.3 ms | 2.7 ms | 7.65× |
| engine_variant_args | 14.7 ms | 9.2 ms | 1.59× |
| game_await | 9.4 ms | 8.9 ms | 1.06× |
| game_self_args | 10.7 ms | 2.7 ms | 4.01× |
| game_member_lines | 18.4 ms | 1.7 ms | 10.78× |
| game_untyped_values | 25.0 ms | 5.1 ms | 4.88× |
| game_setters | 15.6 ms | 2.3 ms | 6.65× |
| game_instances | 21.2 ms | 12.1 ms | 1.75× |
| game_script_values | 12.8 ms | 5.5 ms | 2.31× |
| engine_defaults | 12.3 ms | 9.6 ms | 1.28× |
| game_folded_constants | 109.6 ms | 2.7 ms | 40.50× |
| game_folded_divisors | 43.8 ms | 2.0 ms | 22.02× |
| game_packed_temporaries | 10.6 ms | 2.3 ms | 4.72× |
| game_typed_checks | 9.8 ms | 8.5 ms | 1.16× |
| game_scripted_props | 33.1 ms | 15.5 ms | 2.13× |
| game_sieve | 727.8 ms | 62.9 ms | 11.57× |
| game_sieve_untyped | 1134.1 ms | 468.7 ms | 2.42× |
| game_sieve_array | 920.1 ms | 65.3 ms | 14.10× |
| untyped_len | 44.8 ms | 13.4 ms | 3.34× |
| game_untyped_filter | 60.8 ms | 4.2 ms | 14.35× |
| game_untyped_counts | 35.5 ms | 1.3 ms | 26.92× |
| game_untyped_clamps | 35.0 ms | 0.7 ms | 49.97× |
| game_untyped_vectors | 20.2 ms | 3.6 ms | 5.62× |
| game_untyped_packed_loops | 52.8 ms | 42.5 ms | 1.24× |
| grit_sum_to | 117.1 ms | < 0.1 ms | > 1171× |
| grit_collatz_steps | 762.2 ms | 25.7 ms | 29.65× |
| grit_count_primes | 110.0 ms | 4.7 ms | 23.44× |
| grit_mandelbrot | 189.8 ms | 9.0 ms | 21.15× |
| grit_particles | 19.1 ms | 2.9 ms | 6.53× |
| grit_build_text | 13.4 ms | 10.6 ms | 1.26× |
| grit_count_keys | 47.9 ms | 13.0 ms | 3.69× |
| grit_spawn_nodes | 15.0 ms | 14.7 ms | 1.02× |
| grit_node_properties | 43.6 ms | 22.8 ms | 1.91× |
| grit_self_properties | 29.6 ms | 17.9 ms | 1.65× |

What to expect from a real game (§6.6): typed code doing heavy computation
gains a lot; untyped code gains a little; code that mostly calls the engine
runs at about the same speed. `gdnc report` lists the untyped places that
gain least, with how to type them.

Compiled code must never be slower than the interpreter: `bench.py`
fails if any benchmark's compiled median is above its interpreted one.

Release builds have no symbols or debugger hooks, unless the project
turns on Always Track Call Stacks
([debugging.md](debugging.md#call-stacks-in-release-builds)). Debug builds (Export With
Debug, Run Compiled) are slower than these numbers: they keep a frame per
call for Godot's debugger.

## Method

`python3 tools/bench.py` exports `tests/bench` for macOS in
release twice: interpreted (Godot's stock release template, scripts as
GDScript) and compiled (the GDNC export plugin). Each app runs five times
(nine for the table above), interpreted and compiled runs alternating
so that drift in the machine's speed falls on both; the tables show the
median. Every benchmark's result must be identical in both builds (compared
on each build's first run), or the run fails.

# History

The figures before the latest, and what changed since. Every earlier
measurement, newest first, is in [benchmarks-history.md](benchmarks-history.md),
with the work behind each speed-up (code placement among it).

## Latest figures before the re-run of 2026-12-12

The table that stood at the top of this file before the re-run below (nine
runs each, same machine).

Release exports on Godot 4.8 stable, measured 2026-12-12 06:51 GMT:

| Benchmark | Interpreted | Compiled | Speed-up |
| --- | ---: | ---: | ---: |
| typed_int | 61.4 ms | 3.8 ms | 16.21× |
| typed_float | 41.7 ms | 4.8 ms | 8.64× |
| untyped_logic | 79.6 ms | 20.6 ms | 3.86× |
| vector_math | 17.6 ms | 8.5 ms | 2.08× |
| node_properties | 15.8 ms | 8.9 ms | 1.77× |
| engine_calls | 9.2 ms | 7.4 ms | 1.25× |
| typed_builtin | 9.0 ms | 2.6 ms | 3.48× |
| indexing | 30.6 ms | 2.0 ms | 15.65× |
| dynamic_calls | 14.8 ms | 3.0 ms | 5.02× |
| signal_dispatch | 35.6 ms | 16.7 ms | 2.13× |
| typed_calls | 45.0 ms | 2.7 ms | 16.45× |
| game_members | 8.7 ms | 0.5 ms | 16.54× |
| game_copies | 4.5 ms | 1.5 ms | 3.02× |
| game_typed_arrays | 20.3 ms | 0.9 ms | 21.66× |
| game_object_calls | 32.4 ms | 2.9 ms | 11.33× |
| game_conversions | 25.5 ms | 7.2 ms | 3.52× |
| game_loops | 24.6 ms | 6.0 ms | 4.12× |
| game_match | 55.3 ms | 2.3 ms | 23.71× |
| game_values | 22.6 ms | 5.1 ms | 4.44× |
| game_helpers | 130.7 ms | 12.7 ms | 10.28× |
| game_untyped_members | 26.9 ms | 9.2 ms | 2.93× |
| game_strings | 26.1 ms | 12.4 ms | 2.10× |
| game_grid | 19.4 ms | 0.4 ms | 51.38× |
| game_packed | 19.6 ms | 2.1 ms | 9.45× |
| game_names | 26.7 ms | 8.9 ms | 3.01× |
| game_vectors | 11.9 ms | 1.1 ms | 10.71× |
| game_ui | 10.0 ms | 6.5 ms | 1.53× |
| game_validity | 59.8 ms | 24.0 ms | 2.49× |
| game_hierarchy | 36.9 ms | 7.7 ms | 4.80× |
| dict_string_keys | 13.7 ms | 4.7 ms | 2.91× |
| dict_name_keys | 7.4 ms | 2.6 ms | 2.89× |
| dict_typed | 12.6 ms | 4.7 ms | 2.72× |
| dict_iterate | 6.8 ms | 2.5 ms | 2.70× |
| dict_get_default | 46.7 ms | 12.2 ms | 3.84× |
| untyped_containers | 35.5 ms | 11.4 ms | 3.12× |
| script_engine_props | 18.6 ms | 14.9 ms | 1.24× |
| engine_object_calls | 10.7 ms | 5.2 ms | 2.07× |
| game_autoloads | 14.3 ms | 3.7 ms | 3.85× |
| game_spawn | 12.7 ms | 3.1 ms | 4.13× |
| game_typed_literals | 18.8 ms | 12.4 ms | 1.52× |
| game_typed_loops | 11.0 ms | 2.6 ms | 4.20× |
| game_utilities | 28.2 ms | 3.9 ms | 7.17× |
| game_callables | 9.4 ms | 4.1 ms | 2.30× |
| game_casts | 9.7 ms | 4.4 ms | 2.19× |
| game_coroutines | 14.6 ms | 2.9 ms | 5.01× |
| game_duplicate | 9.8 ms | 8.5 ms | 1.15× |
| game_lambdas | 14.4 ms | 7.6 ms | 1.90× |
| game_self_lambdas | 10.6 ms | 4.5 ms | 2.36× |
| game_variant_utilities | 20.4 ms | 2.7 ms | 7.66× |
| engine_variant_args | 14.7 ms | 9.4 ms | 1.57× |
| game_await | 9.5 ms | 8.9 ms | 1.07× |
| game_self_args | 10.7 ms | 2.7 ms | 4.03× |
| game_member_lines | 18.3 ms | 1.7 ms | 10.78× |
| game_untyped_values | 25.1 ms | 5.1 ms | 4.89× |
| game_setters | 15.5 ms | 2.3 ms | 6.66× |
| game_instances | 21.3 ms | 12.2 ms | 1.75× |
| game_script_values | 12.9 ms | 5.5 ms | 2.32× |
| engine_defaults | 12.4 ms | 9.6 ms | 1.28× |
| game_folded_constants | 114.1 ms | 2.7 ms | 42.10× |
| game_folded_divisors | 44.2 ms | 2.0 ms | 22.02× |
| game_packed_temporaries | 10.4 ms | 2.2 ms | 4.64× |
| game_typed_checks | 9.8 ms | 8.5 ms | 1.15× |
| game_scripted_props | 33.0 ms | 15.5 ms | 2.13× |
| game_sieve | 726.1 ms | 62.9 ms | 11.55× |
| game_sieve_untyped | 1134.1 ms | 466.5 ms | 2.43× |
| game_sieve_array | 919.1 ms | 65.3 ms | 14.08× |
| untyped_len | 45.0 ms | 13.4 ms | 3.36× |
| game_untyped_filter | 60.2 ms | 4.3 ms | 13.86× |
| game_untyped_counts | 35.4 ms | 1.3 ms | 27.02× |
| game_untyped_clamps | 35.0 ms | 0.7 ms | 49.66× |
| game_untyped_vectors | 20.1 ms | 3.7 ms | 5.39× |
| game_untyped_packed_loops | 51.8 ms | 42.8 ms | 1.21× |
| grit_sum_to | 98.4 ms | < 0.1 ms | > 984× |
| grit_collatz_steps | 760.0 ms | 27.2 ms | 27.97× |
| grit_count_primes | 110.1 ms | 4.9 ms | 22.49× |
| grit_mandelbrot | 190.0 ms | 9.2 ms | 20.58× |
| grit_particles | 19.0 ms | 2.9 ms | 6.48× |
| grit_build_text | 13.7 ms | 10.8 ms | 1.27× |
| grit_count_keys | 49.5 ms | 12.9 ms | 3.83× |
| grit_spawn_nodes | 15.5 ms | 14.7 ms | 1.05× |
| grit_node_properties | 44.7 ms | 23.0 ms | 1.94× |
| grit_self_properties | 29.7 ms | 17.8 ms | 1.67× |

## A re-run with no change to the code (2026-12-12)

The same build measured again seven hours later; only the documentation
changed between the two runs. Against the table above, compiled times
moved between −5.6 % (game_conversions) and +4.5 %
(game_packed_temporaries, 2.2 to 2.3 ms), the spread one machine gives
from run to run. Every benchmark stays faster compiled than interpreted.
Real projects: battle-board 5.63× (5.64× before).
