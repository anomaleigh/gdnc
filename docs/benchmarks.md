# Benchmarks

How much faster a GDNC-compiled game runs than the same game interpreted,
measured on what players run: release exports (requirements.md §6.6).

## Latest: release exports

Written by `python3 tools/bench.py --runs 9 --write docs/benchmarks.md`.

By category (§6.6):

- **Typed maths** (typed_int, typed_float, typed_calls, vector_math,
  indexing, typed_builtin): 2.3–18× faster than the interpreter.
- **Untyped logic** (untyped_logic, dynamic_calls, untyped_containers):
  3.3–5.2× faster. In release builds a call by name on an object with a
  compiled script calls its method directly (dynamic_calls).
- **Signals into script methods** (signal_dispatch): 2.2× faster.
- **Engine-heavy code** (node_properties, engine_calls): 1.2–1.8× faster.
  Engine properties are read and written through their getters and
  setters directly where that is exactly what the lookup by name would do
  (no `_get`/`_set` on the object's script), and release builds call
  engine methods without re-validating the object, as the interpreter's
  release build does. Most of the remaining time is in the engine itself.
  Engine properties of an object whose own script is compiled
  (script_engine_props) are 1.3× faster: the lookup by name has to go
  through the script first, as the interpreter's does. Reached through a
  variable of their engine class (game_scripted_props), 2.2× faster.
- **Game-shaped code** (the `game_*` benchmarks: script-typed members and
  calls, copies, typed arrays, conversions, loops, `match`, values built
  from components, helper functions, members by name, Strings, grid
  maths, packed arrays, names compared, 3D maths, user-interface text,
  objects checked for validity, methods through a class hierarchy,
  rectangles, directions and bases changed by their own methods, a
  packed array kept from a function's result, a typed Array of a script
  class taken from an untyped value): 1.19–52× faster. The least gain is
  where most of the time is the engine's own work: a typed Array taken
  from an untyped value (game_typed_checks, 1.19×), where each assignment
  asks the engine for the Array's element type, user-interface text and
  names passed to and from the engine (game_ui, 1.51×) and Strings copied
  around (game_strings, 2.16×).
- **Dictionaries** (the `dict_*` benchmarks: String, StringName and typed
  keys, iteration): 2.6–2.9× faster. Reads with int, StringName and
  String keys find the entry in the engine's memory, and so do writes to
  a key that is already there; new keys are added by the engine. `get()`
  with a default that is a new Array or Dictionary (dict_get_default) is
  3.9× faster: the default is only built when the key is missing.
- **Common patterns** (engine methods returning objects, autoloads, a
  scripted scene instantiated, typed literals, typed loops, utility
  functions, a lambda called, casts, coroutines, a node duplicated):
  1.17–7.7× faster. The least gain is a scripted node duplicated
  (game_duplicate, 1.17×), mostly the engine's own copying, and typed
  literals built in a loop (game_typed_literals, 1.52×), mostly the
  engine building typed containers.
- **Patterns a second look at the compiled output found** (lambdas made
  and passed to filter() and others, lambdas reading their object's
  members, utility functions taking Variants, engine methods taking or
  returning Variants, an await resumed by a signal, `self` and a method
  used as values, members read over several lines, untyped values,
  members set directly and by name, objects made and dropped, a class held
  in a variable, engine methods given their defaults): 1.04–11× faster.
  The least gain is a coroutine suspended and resumed by a signal
  (game_await, 1.04×), mostly the engine's signal and Callable work, and
  engine methods given their defaults (engine_defaults, 1.28×), mostly the
  engine's own work.
- **Constants Godot folds** (game_folded_constants, game_folded_divisors:
  math functions and `**` of constants): 23–44× faster. Their value can
  depend on the machine, so compiled code computes them once on the
  device, as the interpreter does when it loads the script.
- **A sieve of Eratosthenes** (primes up to 20,000,000 in packed arrays,
  as a user wrote one to compare GDNC with C++): typed (game_sieve)
  11.6× faster, untyped (game_sieve_untyped) 2.6× faster. Untyped, every
  operation checks the types of its values at run time, as GDScript's
  must; typed, the loops are plain machine arithmetic. game_sieve_array,
  the same count written as a textbook segmented sieve often is (marks in
  an `Array[bool]`, segments of √20,000,000, members for the primes and
  the count), is 17× faster, a little faster than game_sieve: a typed local
  array that never leaves its function is held as plain values, bools
  here, where GDScript keeps each mark as a whole Variant and checks every
  write to it (read-only, shared, of type bool).
- **Untyped code** (untyped locals as code often has them: an audio-style
  filter, loops over untyped counts indexing a packed array, game state
  kept in range with `clamp()`, `lerp()`, `max()` and `min()`, int and
  float utility functions given untyped values, movement with vector
  locals; `len()` of untyped values; untyped loops over packed
  arrays and a String): 1.45–52× faster (game_untyped_filter 14.8×,
  game_untyped_counts 27×, game_untyped_clamps 52×,
  game_untyped_int_utilities 8.3×, game_untyped_vectors 5.8×,
  untyped_len 3.3×). The least gain is untyped loops over packed
  arrays and a String (game_untyped_packed_loops, 1.45×): in loops over
  Strings and PackedStringArrays each element is still a String copied as
  the interpreter copies it.
  An untyped local whose every value has one type (an int, a float, a
  bool, a vector, a Color...) is compiled as if declared with that type,
  wherever GDScript's own rules give the same result.
- **Grit's benchmarks** (the `grit_*` benchmarks, ported unchanged from
  [Grit](https://github.com/DasDarki/grit) with its inputs): 1.07–31×
  faster; `grit_sum_to` is reduced to a formula by the C++ compiler. See
  [the history](benchmarks-history.md#grits-benchmarks-and-what-they-led-to-2026-11-30)
  for a comparison with Grit's published times.
- **Real projects** (`tools/real_projects_check.py`, release exports):
  battle-board's seeded computer-against-computer matches run 5.75× faster
  compiled (the board AI 5.72×, the fight AI 6.50×, the fight simulation
  7.00×).

Machine: Apple M4 (macOS). Godot 4.8.stable, measured 2026-12-13 14:45 GMT.

<!-- release results -->

| Benchmark | Interpreted | Compiled | Speed-up |
| --- | ---: | ---: | ---: |
| typed_int | 61.3 ms | 3.7 ms | 16.72× |
| typed_float | 41.6 ms | 4.9 ms | 8.57× |
| untyped_logic | 79.6 ms | 20.2 ms | 3.94× |
| vector_math | 18.2 ms | 7.8 ms | 2.32× |
| node_properties | 15.7 ms | 8.8 ms | 1.78× |
| engine_calls | 9.2 ms | 7.3 ms | 1.25× |
| typed_builtin | 9.0 ms | 2.6 ms | 3.42× |
| indexing | 30.7 ms | 1.9 ms | 16.31× |
| dynamic_calls | 14.7 ms | 2.8 ms | 5.18× |
| signal_dispatch | 35.8 ms | 16.4 ms | 2.18× |
| typed_calls | 45.4 ms | 2.5 ms | 17.87× |
| game_members | 8.6 ms | 0.5 ms | 16.95× |
| game_copies | 4.5 ms | 1.5 ms | 3.08× |
| game_typed_arrays | 19.2 ms | 0.5 ms | 42.01× |
| game_typed_paths | 7.1 ms | 1.5 ms | 4.60× |
| game_object_calls | 32.1 ms | 2.8 ms | 11.26× |
| game_conversions | 23.6 ms | 6.7 ms | 3.51× |
| game_loops | 24.6 ms | 5.9 ms | 4.20× |
| game_match | 54.8 ms | 2.3 ms | 23.61× |
| game_values | 22.4 ms | 5.0 ms | 4.52× |
| game_helpers | 130.1 ms | 12.8 ms | 10.14× |
| game_untyped_members | 27.1 ms | 9.2 ms | 2.96× |
| game_strings | 26.0 ms | 12.1 ms | 2.16× |
| game_grid | 19.6 ms | 0.4 ms | 52.28× |
| game_packed | 20.2 ms | 2.1 ms | 9.74× |
| game_names | 26.4 ms | 8.9 ms | 2.97× |
| game_vectors | 11.9 ms | 1.1 ms | 10.98× |
| game_shape_methods | 17.2 ms | 1.5 ms | 11.15× |
| game_ui | 9.8 ms | 6.5 ms | 1.51× |
| game_validity | 59.1 ms | 24.1 ms | 2.45× |
| game_hierarchy | 36.5 ms | 7.5 ms | 4.87× |
| dict_string_keys | 13.5 ms | 4.6 ms | 2.93× |
| dict_name_keys | 7.2 ms | 2.5 ms | 2.88× |
| dict_typed | 12.7 ms | 4.4 ms | 2.88× |
| dict_iterate | 6.7 ms | 2.6 ms | 2.64× |
| dict_get_default | 46.3 ms | 11.8 ms | 3.94× |
| untyped_containers | 35.9 ms | 10.9 ms | 3.29× |
| script_engine_props | 18.6 ms | 14.6 ms | 1.28× |
| engine_object_calls | 10.7 ms | 5.1 ms | 2.09× |
| game_autoloads | 14.2 ms | 3.6 ms | 3.92× |
| game_spawn | 12.3 ms | 3.0 ms | 4.12× |
| game_typed_literals | 18.6 ms | 12.3 ms | 1.52× |
| game_typed_loops | 11.0 ms | 2.5 ms | 4.36× |
| game_utilities | 28.2 ms | 3.6 ms | 7.74× |
| game_callables | 9.2 ms | 3.9 ms | 2.33× |
| game_casts | 9.6 ms | 4.5 ms | 2.16× |
| game_coroutines | 14.3 ms | 2.9 ms | 5.00× |
| game_duplicate | 9.6 ms | 8.2 ms | 1.17× |
| game_lambdas | 14.2 ms | 7.5 ms | 1.89× |
| game_self_lambdas | 10.6 ms | 4.5 ms | 2.36× |
| game_variant_utilities | 20.3 ms | 2.6 ms | 7.78× |
| engine_variant_args | 14.7 ms | 9.5 ms | 1.54× |
| game_await | 9.3 ms | 8.9 ms | 1.04× |
| game_self_args | 10.5 ms | 2.7 ms | 3.94× |
| game_member_lines | 18.2 ms | 1.7 ms | 10.72× |
| game_untyped_values | 25.0 ms | 5.3 ms | 4.75× |
| game_setters | 15.4 ms | 2.3 ms | 6.57× |
| game_instances | 20.7 ms | 12.0 ms | 1.72× |
| game_script_values | 12.8 ms | 5.6 ms | 2.30× |
| engine_defaults | 12.0 ms | 9.3 ms | 1.28× |
| game_folded_constants | 115.8 ms | 2.6 ms | 43.83× |
| game_folded_divisors | 43.7 ms | 1.9 ms | 23.03× |
| game_packed_temporaries | 10.4 ms | 2.2 ms | 4.69× |
| game_typed_checks | 10.2 ms | 8.6 ms | 1.19× |
| game_scripted_props | 33.1 ms | 15.4 ms | 2.15× |
| game_sieve | 726.6 ms | 62.6 ms | 11.60× |
| game_sieve_untyped | 1132.3 ms | 431.1 ms | 2.63× |
| game_sieve_array | 914.6 ms | 54.4 ms | 16.81× |
| untyped_len | 45.4 ms | 13.9 ms | 3.27× |
| game_untyped_filter | 60.1 ms | 4.1 ms | 14.81× |
| game_untyped_counts | 35.4 ms | 1.3 ms | 27.38× |
| game_untyped_clamps | 35.1 ms | 0.7 ms | 51.57× |
| game_untyped_int_utilities | 18.5 ms | 2.2 ms | 8.33× |
| game_untyped_vectors | 20.2 ms | 3.5 ms | 5.84× |
| game_untyped_packed_loops | 51.4 ms | 35.6 ms | 1.45× |
| grit_sum_to | 99.0 ms | < 0.1 ms | > 990× |
| grit_collatz_steps | 763.9 ms | 25.0 ms | 30.56× |
| grit_count_primes | 109.8 ms | 4.5 ms | 24.63× |
| grit_mandelbrot | 189.0 ms | 8.9 ms | 21.24× |
| grit_particles | 19.0 ms | 2.4 ms | 7.78× |
| grit_build_text | 13.4 ms | 10.4 ms | 1.29× |
| grit_count_keys | 49.1 ms | 12.8 ms | 3.84× |
| grit_spawn_nodes | 15.2 ms | 14.2 ms | 1.07× |
| grit_node_properties | 44.3 ms | 23.4 ms | 1.90× |
| grit_self_properties | 29.5 ms | 17.8 ms | 1.66× |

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


## Latest figures before the re-run of 2026-12-13

The table that stood at the top of this file before the work below (nine
runs each, same machine).

Release exports on Godot 4.8 stable, measured 2026-12-13 09:39 GMT:

| Benchmark | Interpreted | Compiled | Speed-up |
| --- | ---: | ---: | ---: |
| typed_int | 61.6 ms | 3.7 ms | 16.81× |
| typed_float | 41.9 ms | 4.8 ms | 8.63× |
| untyped_logic | 79.0 ms | 20.3 ms | 3.89× |
| vector_math | 17.6 ms | 8.1 ms | 2.19× |
| node_properties | 15.7 ms | 8.8 ms | 1.77× |
| engine_calls | 9.2 ms | 7.4 ms | 1.24× |
| typed_builtin | 8.6 ms | 2.5 ms | 3.38× |
| indexing | 31.5 ms | 1.9 ms | 16.69× |
| dynamic_calls | 14.6 ms | 2.8 ms | 5.14× |
| signal_dispatch | 36.0 ms | 16.5 ms | 2.19× |
| typed_calls | 45.2 ms | 2.5 ms | 17.90× |
| game_members | 8.6 ms | 0.5 ms | 16.67× |
| game_copies | 4.5 ms | 1.5 ms | 3.05× |
| game_typed_arrays | 19.8 ms | 0.5 ms | 42.83× |
| game_typed_paths | 7.1 ms | 1.5 ms | 4.61× |
| game_object_calls | 32.3 ms | 2.7 ms | 11.87× |
| game_conversions | 25.1 ms | 6.7 ms | 3.74× |
| game_loops | 25.2 ms | 5.9 ms | 4.23× |
| game_match | 55.5 ms | 2.4 ms | 23.52× |
| game_values | 22.5 ms | 5.0 ms | 4.53× |
| game_helpers | 130.1 ms | 12.9 ms | 10.10× |
| game_untyped_members | 26.9 ms | 9.2 ms | 2.91× |
| game_strings | 26.1 ms | 11.8 ms | 2.21× |
| game_grid | 19.4 ms | 0.4 ms | 51.94× |
| game_packed | 20.4 ms | 2.1 ms | 9.82× |
| game_names | 26.6 ms | 9.0 ms | 2.98× |
| game_vectors | 11.9 ms | 1.1 ms | 10.92× |
| game_ui | 9.9 ms | 6.5 ms | 1.54× |
| game_validity | 59.4 ms | 25.0 ms | 2.37× |
| game_hierarchy | 36.4 ms | 7.5 ms | 4.87× |
| dict_string_keys | 13.6 ms | 4.6 ms | 2.93× |
| dict_name_keys | 7.4 ms | 2.6 ms | 2.87× |
| dict_typed | 12.7 ms | 4.4 ms | 2.86× |
| dict_iterate | 6.7 ms | 2.6 ms | 2.61× |
| dict_get_default | 45.8 ms | 12.3 ms | 3.72× |
| untyped_containers | 36.0 ms | 10.9 ms | 3.30× |
| script_engine_props | 18.4 ms | 14.7 ms | 1.25× |
| engine_object_calls | 10.7 ms | 5.2 ms | 2.08× |
| game_autoloads | 14.3 ms | 3.7 ms | 3.88× |
| game_spawn | 12.7 ms | 2.9 ms | 4.33× |
| game_typed_literals | 18.8 ms | 12.3 ms | 1.53× |
| game_typed_loops | 11.0 ms | 2.6 ms | 4.28× |
| game_utilities | 28.5 ms | 3.7 ms | 7.77× |
| game_callables | 9.3 ms | 4.0 ms | 2.34× |
| game_casts | 9.5 ms | 4.4 ms | 2.15× |
| game_coroutines | 14.4 ms | 2.9 ms | 5.03× |
| game_duplicate | 9.7 ms | 8.3 ms | 1.18× |
| game_lambdas | 14.3 ms | 7.5 ms | 1.90× |
| game_self_lambdas | 10.6 ms | 4.6 ms | 2.30× |
| game_variant_utilities | 20.4 ms | 2.6 ms | 7.79× |
| engine_variant_args | 14.7 ms | 9.5 ms | 1.54× |
| game_await | 9.4 ms | 8.8 ms | 1.07× |
| game_self_args | 10.5 ms | 2.7 ms | 3.91× |
| game_member_lines | 18.5 ms | 1.7 ms | 10.73× |
| game_untyped_values | 25.0 ms | 5.2 ms | 4.77× |
| game_setters | 15.4 ms | 2.3 ms | 6.56× |
| game_instances | 20.6 ms | 11.9 ms | 1.72× |
| game_script_values | 12.7 ms | 5.8 ms | 2.20× |
| engine_defaults | 12.1 ms | 9.4 ms | 1.28× |
| game_folded_constants | 109.8 ms | 2.6 ms | 41.44× |
| game_folded_divisors | 43.8 ms | 1.9 ms | 23.03× |
| game_packed_temporaries | 10.4 ms | 2.2 ms | 4.68× |
| game_typed_checks | 9.8 ms | 8.6 ms | 1.14× |
| game_scripted_props | 33.1 ms | 15.3 ms | 2.16× |
| game_sieve | 723.8 ms | 62.7 ms | 11.55× |
| game_sieve_untyped | 1134.7 ms | 440.2 ms | 2.58× |
| game_sieve_array | 915.4 ms | 54.6 ms | 16.77× |
| untyped_len | 45.3 ms | 14.1 ms | 3.20× |
| game_untyped_filter | 60.5 ms | 4.1 ms | 14.75× |
| game_untyped_counts | 35.7 ms | 1.3 ms | 27.81× |
| game_untyped_clamps | 34.9 ms | 0.7 ms | 50.56× |
| game_untyped_int_utilities | 18.7 ms | 2.2 ms | 8.65× |
| game_untyped_vectors | 20.3 ms | 3.5 ms | 5.86× |
| game_untyped_packed_loops | 51.8 ms | 35.7 ms | 1.45× |
| grit_sum_to | 101.3 ms | < 0.1 ms | > 1013× |
| grit_collatz_steps | 758.5 ms | 25.0 ms | 30.32× |
| grit_count_primes | 109.9 ms | 4.5 ms | 24.27× |
| grit_mandelbrot | 189.0 ms | 8.9 ms | 21.19× |
| grit_particles | 19.0 ms | 2.5 ms | 7.55× |
| grit_build_text | 13.2 ms | 10.5 ms | 1.25× |
| grit_count_keys | 48.4 ms | 12.9 ms | 3.76× |
| grit_spawn_nodes | 15.2 ms | 14.5 ms | 1.05× |
| grit_node_properties | 44.5 ms | 23.1 ms | 1.93× |
| grit_self_properties | 29.5 ms | 18.0 ms | 1.64× |

## Inline Rect2, Basis and Vector2 methods, and battle-board's latest version (2026-12-13)

Work since the table above:

- **`Rect2.has_point()`, `Rect2.grow()`, `Basis.scaled()` and
  `Vector2.orthogonal()`** are computed inline, line for line the engine's
  code: game_shape_methods (new: hit tests against grown rectangles, a
  direction turned, a Basis scaled) is 11× faster than the interpreter,
  3.7 to 1.6 ms against the previous build in an interleaved run.
- **battle-board** is measured on its latest version (its copy had been
  taken on 2026-11-29): 5.75× (5.74× on the earlier copy).
  `real_projects_check.py` now sets `gdnc/compile_scripts` off in the
  preset's own line, which the project now writes, and fails if the
  interpreted export holds no GDScript.

Every other benchmark moved between −4.2 % (game_match) and +4.0 %
(typed_builtin), within the spread of the last re-run (−5.6 % to +4.5 %),
on unchanged machine code. Every benchmark stays faster compiled than
interpreted.
