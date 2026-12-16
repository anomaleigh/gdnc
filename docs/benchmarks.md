# Benchmarks

How much faster a GDNC-compiled game runs than the same game interpreted,
measured on what players run: release exports (requirements.md §6.6).

## Latest: release exports

Written by `python3 tools/bench.py --runs 9 --write docs/benchmarks.md`.

By category (§6.6):

- **Typed maths** (typed_int, typed_float, typed_calls, vector_math,
  indexing, typed_builtin): 2.2–17× faster than the interpreter.
- **Untyped logic** (untyped_logic, dynamic_calls, untyped_containers):
  3.3–5.3× faster. In release builds a call by name on an object with a
  compiled script calls its method directly (dynamic_calls).
- **Signals into script methods** (signal_dispatch): 2.2× faster.
- **Engine-heavy code** (node_properties, engine_calls): 1.2–1.8× faster.
  Engine properties are read and written through their getters and
  setters directly where that is exactly what the lookup by name would do
  (no `_get`/`_set` on the object's script), and release builds call
  engine methods without re-validating the object, as the interpreter's
  release build does. Most of the remaining time is in the engine itself.
  Engine properties of an object whose own script is compiled
  (script_engine_props) are 2.2× faster, with the object in an untyped
  local that only ever holds one type; reached through a variable of their
  engine class (game_scripted_props), 2.1×.
- **Game-shaped code** (the `game_*` benchmarks: script-typed members and
  calls, copies, typed arrays, conversions, loops, `match`, values built
  from components, helper functions, members by name, Strings, grid
  maths, packed arrays, names compared, 3D maths, user-interface text,
  objects checked for validity, methods through a class hierarchy,
  rectangles, directions and bases changed by their own methods, a
  packed array kept from a function's result, a typed Array of a script
  class taken from an untyped value): 1.6–52× faster. The least gain is
  where most of the time is the engine's own work: user-interface text and
  names passed to and from the engine (game_ui, 1.58×) and Strings copied
  around (game_strings, 2.19×).
- **Dictionaries** (the `dict_*` benchmarks: String, StringName and typed
  keys, iteration): 2.6–2.9× faster. Reads with int, StringName and
  String keys find the entry in the engine's memory, and so do writes to
  a key that is already there; new keys are added by the engine. `get()`
  with a default that is a new Array or Dictionary (dict_get_default) is
  3.8× faster: the default is only built when the key is missing.
- **Common patterns** (engine methods returning objects, autoloads, a
  scripted scene instantiated, typed literals, typed loops, utility
  functions, a lambda called, casts, coroutines, a node duplicated):
  1.17–7.6× faster. The least gain is a scripted node duplicated
  (game_duplicate, 1.17×), mostly the engine's own copying, and typed
  literals built in a loop (game_typed_literals, 1.48×), mostly the
  engine building typed containers.
- **Patterns a second look at the compiled output found** (lambdas made
  and passed to filter() and others, lambdas reading their object's
  members, utility functions taking Variants, engine methods taking or
  returning Variants, an await resumed by a signal, `self` and a method
  used as values, members read over several lines, untyped values,
  members set directly and by name, objects made and dropped, a class held
  in a variable, engine methods given their defaults, Arrays and Dictionaries the engine
  returns): 1.12–11× faster.
  The least gain is a coroutine suspended and resumed by a signal
  (game_await, 1.12×), mostly the engine's signal and Callable work, and
  engine methods given their defaults (engine_defaults, 1.28×), mostly the
  engine's own work.
- **Constants Godot folds** (game_folded_constants, game_folded_divisors:
  math functions and `**` of constants): 22–40× faster. Their value can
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
  arrays and a String): 1.44–49× faster (game_untyped_filter 13.8×,
  game_untyped_counts 27×, game_untyped_clamps 49×,
  game_untyped_int_utilities 8.5×, game_untyped_vectors 5.5×,
  untyped_len 3.2×). The least gain is untyped loops over packed
  arrays and a String (game_untyped_packed_loops, 1.44×): in loops over
  Strings and PackedStringArrays each element is still a String copied as
  the interpreter copies it.
  An untyped local whose every value has one type (an int, a float, a
  bool, a vector, a Color...) is compiled as if declared with that type,
  wherever GDScript's own rules give the same result.
- **Grit's benchmarks** (the `grit_*` benchmarks, ported unchanged from
  [Grit](https://github.com/DasDarki/grit) with its inputs): 1.03–29×
  faster; `grit_sum_to` is reduced to a formula by the C++ compiler. See
  [the history](benchmarks-history.md#grits-benchmarks-and-what-they-led-to-2026-11-30)
  for a comparison with Grit's published times.
- **Real projects** (`tools/real_projects_check.py`, release exports):
  battle-board's seeded computer-against-computer matches run 5.82× faster
  compiled (the board AI 5.79×, the fight AI 6.59×, the fight simulation
  7.15×).

Machine: Apple M4 (macOS). Godot 4.8.stable, measured 2026-12-16 06:04 GMT.

<!-- release results -->

| Benchmark | Interpreted | Compiled | Speed-up |
| --- | ---: | ---: | ---: |
| typed_int | 61.2 ms | 3.7 ms | 16.41× |
| typed_float | 41.5 ms | 4.9 ms | 8.53× |
| untyped_logic | 78.8 ms | 20.6 ms | 3.82× |
| vector_math | 18.0 ms | 8.4 ms | 2.15× |
| node_properties | 15.7 ms | 8.9 ms | 1.76× |
| engine_calls | 9.1 ms | 7.4 ms | 1.22× |
| typed_builtin | 8.9 ms | 2.6 ms | 3.40× |
| indexing | 31.5 ms | 1.9 ms | 16.65× |
| dynamic_calls | 15.0 ms | 2.8 ms | 5.27× |
| signal_dispatch | 36.3 ms | 16.5 ms | 2.20× |
| typed_calls | 45.0 ms | 2.7 ms | 16.41× |
| game_members | 8.8 ms | 0.5 ms | 16.45× |
| game_copies | 4.6 ms | 1.5 ms | 3.06× |
| game_typed_arrays | 20.1 ms | 0.5 ms | 42.33× |
| game_typed_paths | 7.1 ms | 1.6 ms | 4.34× |
| game_object_calls | 32.0 ms | 2.9 ms | 11.11× |
| game_conversions | 25.4 ms | 7.2 ms | 3.54× |
| game_loops | 25.2 ms | 6.0 ms | 4.22× |
| game_match | 55.1 ms | 2.3 ms | 23.90× |
| game_values | 22.3 ms | 5.0 ms | 4.44× |
| game_helpers | 130.6 ms | 13.2 ms | 9.87× |
| game_untyped_members | 26.9 ms | 9.2 ms | 2.92× |
| game_strings | 26.1 ms | 11.9 ms | 2.19× |
| game_grid | 19.5 ms | 0.4 ms | 52.01× |
| game_packed | 20.0 ms | 2.1 ms | 9.62× |
| game_names | 26.6 ms | 9.0 ms | 2.97× |
| game_vectors | 11.9 ms | 1.1 ms | 10.68× |
| game_shape_methods | 17.5 ms | 1.5 ms | 11.41× |
| game_ui | 9.9 ms | 6.3 ms | 1.58× |
| game_validity | 59.6 ms | 16.6 ms | 3.59× |
| game_object_compare | 32.2 ms | 8.9 ms | 3.64× |
| game_hierarchy | 36.6 ms | 7.6 ms | 4.80× |
| dict_string_keys | 13.5 ms | 4.6 ms | 2.95× |
| dict_name_keys | 7.3 ms | 2.6 ms | 2.85× |
| dict_typed | 12.7 ms | 4.4 ms | 2.86× |
| dict_iterate | 6.7 ms | 2.6 ms | 2.59× |
| dict_get_default | 46.3 ms | 12.3 ms | 3.77× |
| untyped_containers | 36.2 ms | 11.0 ms | 3.28× |
| script_engine_props | 18.7 ms | 8.4 ms | 2.23× |
| engine_object_calls | 10.8 ms | 4.7 ms | 2.31× |
| game_autoloads | 14.3 ms | 3.7 ms | 3.90× |
| game_spawn | 12.4 ms | 2.9 ms | 4.21× |
| game_typed_literals | 18.7 ms | 12.6 ms | 1.48× |
| game_typed_loops | 11.0 ms | 2.6 ms | 4.17× |
| game_utilities | 28.4 ms | 3.7 ms | 7.63× |
| game_callables | 9.2 ms | 4.3 ms | 2.13× |
| game_casts | 9.6 ms | 4.4 ms | 2.17× |
| game_coroutines | 14.2 ms | 2.9 ms | 4.88× |
| game_duplicate | 9.8 ms | 8.4 ms | 1.17× |
| game_lambdas | 14.2 ms | 7.8 ms | 1.82× |
| game_self_lambdas | 10.6 ms | 4.7 ms | 2.26× |
| game_variant_utilities | 20.5 ms | 2.6 ms | 7.77× |
| engine_variant_args | 14.6 ms | 9.5 ms | 1.53× |
| game_await | 9.4 ms | 8.4 ms | 1.12× |
| game_self_args | 10.6 ms | 2.6 ms | 4.00× |
| game_member_lines | 18.4 ms | 1.7 ms | 10.89× |
| game_untyped_values | 25.1 ms | 5.2 ms | 4.81× |
| game_setters | 15.3 ms | 2.4 ms | 6.47× |
| game_instances | 21.0 ms | 12.0 ms | 1.75× |
| game_script_values | 12.8 ms | 4.6 ms | 2.79× |
| engine_defaults | 12.4 ms | 9.6 ms | 1.28× |
| engine_heap_results | 52.2 ms | 30.0 ms | 1.74× |
| game_folded_constants | 108.2 ms | 2.7 ms | 39.85× |
| game_folded_divisors | 43.7 ms | 2.0 ms | 21.89× |
| game_packed_temporaries | 10.2 ms | 2.3 ms | 4.46× |
| game_typed_checks | 9.8 ms | 1.8 ms | 5.57× |
| game_scripted_props | 33.2 ms | 15.6 ms | 2.13× |
| game_sieve | 728.8 ms | 62.9 ms | 11.58× |
| game_sieve_untyped | 1129.1 ms | 439.4 ms | 2.57× |
| game_sieve_array | 915.6 ms | 55.4 ms | 16.53× |
| untyped_len | 45.5 ms | 14.1 ms | 3.22× |
| game_untyped_filter | 60.0 ms | 4.3 ms | 13.83× |
| game_untyped_counts | 35.3 ms | 1.3 ms | 26.73× |
| game_untyped_clamps | 35.0 ms | 0.7 ms | 49.48× |
| game_untyped_int_utilities | 18.4 ms | 2.2 ms | 8.48× |
| game_untyped_vectors | 20.3 ms | 3.7 ms | 5.46× |
| game_untyped_packed_loops | 51.6 ms | 35.9 ms | 1.44× |
| grit_sum_to | 101.2 ms | < 0.1 ms | > 1012× |
| grit_collatz_steps | 758.4 ms | 26.5 ms | 28.63× |
| grit_count_primes | 109.8 ms | 4.8 ms | 22.78× |
| grit_mandelbrot | 190.4 ms | 9.0 ms | 21.12× |
| grit_particles | 19.1 ms | 2.5 ms | 7.60× |
| grit_build_text | 13.4 ms | 10.8 ms | 1.24× |
| grit_count_keys | 48.4 ms | 12.9 ms | 3.74× |
| grit_spawn_nodes | 15.0 ms | 14.5 ms | 1.03× |
| grit_node_properties | 44.9 ms | 23.1 ms | 1.94× |
| grit_self_properties | 29.7 ms | 18.2 ms | 1.63× |

What to expect from a real game (§6.6): typed code doing heavy computation
gains a lot; untyped code gains a little; code that mostly calls the engine
runs at about the same speed. `gdnc report` lists the untyped places that
gain least, with how to type them.

Compiled code must never be slower than the interpreter: `bench.py`
fails if any benchmark's compiled median is above its interpreted one.
Web exports are measured on their own ([below](#web-exports)).

Release builds have no symbols or debugger hooks, unless the project
turns on Always Track Call Stacks
([debugging.md](debugging.md#call-stacks-in-release-builds)). Debug builds (Export With
Debug, Run Compiled) are slower than these numbers: they keep a frame per
call for Godot's debugger.

## Web exports

Measured 2026-12-16 on Godot 4.8 stable, in headless Chrome 159 on an M4
Mac, with `python3 tools/web_bench.py`; every result matched the
interpreted game's.

A release export for the web links the game's compiled scripts into
Godot's web engine, as one WebAssembly module. Exports that cannot
([exporting.md](exporting.md#web-exports) says which) ship them as a module
of their own **beside** the engine, on Godot's template with Extensions
Support, where each call between the two costs more. The speed-ups below
are all against the interpreted game on Godot's standard web template,
which a game without GDNC ships on.

A real game, battle-board's ten computer-against-computer matches (median
of three release exports, played in turn; every build played the same
matches):

| Web build | Interpreted | Compiled, linked in | Speed-up | Compiled, beside | Speed-up |
| --- | ---: | ---: | ---: | ---: | ---: |
| single-threaded | 50.0 s | 9.5 s | **5.3×** | 11.3 s | 4.4× |
| multi-threaded | 51.6 s | 9.9 s | **5.2×** | 11.9 s | 4.3× |

On macOS the same matches run 5.8× faster.

Over the benchmarks (geometric mean of all but grit_sum_to, which takes no
measurable time compiled), compiled code linked in is 4.0× faster, with or
without threads, and beside the engine 3.5×. Linked in, typed maths is
3.9–35× faster, untyped logic 2.4–3.1×, signals into script methods 1.9×
and engine-heavy code 1.9–2.8×.

**Code that mostly calls the engine** gains least, as on desktop, since
most of its time is the engine's own work: `await` on a signal
(game_await), nodes created and added one by one (grit_spawn_nodes), a
scripted node duplicated (game_duplicate). The table has their figures.

**Download size.** battle-board (140 scripts), single-threaded, gzipped:
13.2 MB of WebAssembly linked in, 14.2 MB beside the engine, and 9.6 MB
interpreted.

Single-threaded (Godot's default for web exports), median of five:

| Benchmark | Interpreted | Compiled, linked in | Speed-up | Interpreted, extensions | Compiled, beside | Speed-up |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| typed_int | 275.1 ms | 10.4 ms | 26.56× | 289.2 ms | 10.2 ms | 26.98× |
| typed_float | 219.7 ms | 6.6 ms | 33.13× | 220.0 ms | 6.4 ms | 34.57× |
| untyped_logic | 131.7 ms | 44.7 ms | 2.95× | 153.6 ms | 47.5 ms | 2.77× |
| vector_math | 80.3 ms | 13.4 ms | 6.00× | 81.8 ms | 12.2 ms | 6.61× |
| node_properties | 57.3 ms | 20.8 ms | 2.76× | 60.3 ms | 31.3 ms | 1.83× |
| engine_calls | 37.0 ms | 19.0 ms | 1.95× | 41.1 ms | 23.0 ms | 1.61× |
| typed_builtin | 37.8 ms | 9.5 ms | 3.97× | 40.3 ms | 10.5 ms | 3.62× |
| indexing | 58.0 ms | 5.5 ms | 10.48× | 60.5 ms | 6.4 ms | 9.08× |
| dynamic_calls | 21.7 ms | 8.9 ms | 2.44× | 25.1 ms | 11.5 ms | 1.89× |
| signal_dispatch | 65.6 ms | 34.7 ms | 1.89× | 78.8 ms | 49.5 ms | 1.33× |
| typed_calls | 70.0 ms | 3.7 ms | 19.11× | 77.7 ms | 3.7 ms | 19.01× |
| game_members | 25.0 ms | 1.7 ms | 15.04× | 29.2 ms | 1.9 ms | 13.46× |
| game_copies | 7.6 ms | 4.0 ms | 1.90× | 8.6 ms | 4.8 ms | 1.57× |
| game_typed_arrays | 104.4 ms | 2.7 ms | 38.40× | 104.4 ms | 3.1 ms | 34.02× |
| game_typed_paths | 11.7 ms | 3.2 ms | 3.66× | 11.8 ms | 3.5 ms | 3.36× |
| game_object_calls | 53.4 ms | 6.1 ms | 8.77× | 62.1 ms | 6.7 ms | 8.04× |
| game_conversions | 46.5 ms | 11.1 ms | 4.19× | 48.0 ms | 10.8 ms | 4.29× |
| game_loops | 41.4 ms | 10.2 ms | 4.07× | 50.1 ms | 11.1 ms | 3.73× |
| game_match | 267.6 ms | 7.0 ms | 38.07× | 269.5 ms | 7.7 ms | 34.80× |
| game_values | 114.0 ms | 10.1 ms | 11.24× | 118.0 ms | 11.4 ms | 10.01× |
| game_helpers | 282.2 ms | 33.0 ms | 8.56× | 307.1 ms | 36.9 ms | 7.64× |
| game_untyped_members | 49.5 ms | 27.9 ms | 1.78× | 55.9 ms | 33.2 ms | 1.49× |
| game_strings | 47.4 ms | 24.2 ms | 1.96× | 50.2 ms | 25.9 ms | 1.83× |
| game_grid | 35.1 ms | 1.4 ms | 24.21× | 37.2 ms | 1.4 ms | 24.55× |
| game_packed | 38.0 ms | 5.6 ms | 6.75× | 39.6 ms | 6.8 ms | 5.63× |
| game_names | 45.0 ms | 22.1 ms | 2.04× | 47.7 ms | 25.9 ms | 1.74× |
| game_vectors | 22.8 ms | 2.4 ms | 9.52× | 23.2 ms | 2.3 ms | 10.02× |
| game_shape_methods | 26.1 ms | 4.5 ms | 5.84× | 26.0 ms | 4.9 ms | 5.32× |
| game_ui | 20.1 ms | 16.8 ms | 1.20× | 21.6 ms | 19.2 ms | 1.05× |
| game_validity | 95.7 ms | 33.8 ms | 2.83× | 108.5 ms | 46.0 ms | 2.08× |
| game_object_compare | 41.0 ms | 22.0 ms | 1.87× | 42.9 ms | 24.3 ms | 1.69× |
| game_hierarchy | 65.0 ms | 14.2 ms | 4.59× | 70.9 ms | 15.5 ms | 4.20× |
| dict_string_keys | 23.9 ms | 10.0 ms | 2.40× | 27.3 ms | 10.7 ms | 2.24× |
| dict_name_keys | 13.2 ms | 6.8 ms | 1.94× | 14.8 ms | 7.5 ms | 1.77× |
| dict_typed | 23.2 ms | 8.6 ms | 2.72× | 26.3 ms | 8.7 ms | 2.66× |
| dict_iterate | 11.3 ms | 6.5 ms | 1.72× | 11.9 ms | 6.8 ms | 1.64× |
| dict_get_default | 64.6 ms | 23.4 ms | 2.76× | 70.2 ms | 26.3 ms | 2.46× |
| untyped_containers | 67.8 ms | 25.4 ms | 2.67× | 72.7 ms | 27.6 ms | 2.46× |
| script_engine_props | 41.7 ms | 19.9 ms | 2.10× | 49.2 ms | 28.3 ms | 1.48× |
| engine_object_calls | 21.2 ms | 17.4 ms | 1.22× | 21.8 ms | 20.8 ms | 1.02× |
| game_autoloads | 25.5 ms | 8.5 ms | 3.00× | 32.2 ms | 11.7 ms | 2.17× |
| game_spawn | 19.4 ms | 6.9 ms | 2.82× | 22.6 ms | 7.8 ms | 2.50× |
| game_typed_literals | 26.0 ms | 20.0 ms | 1.30× | 28.4 ms | 25.4 ms | 1.02× |
| game_typed_loops | 15.6 ms | 6.8 ms | 2.30× | 16.3 ms | 9.5 ms | 1.64× |
| game_utilities | 47.4 ms | 5.2 ms | 9.18× | 53.6 ms | 5.0 ms | 9.46× |
| game_callables | 19.4 ms | 13.6 ms | 1.43× | 20.6 ms | 18.5 ms | 1.05× |
| game_casts | 16.7 ms | 11.8 ms | 1.41× | 18.1 ms | 14.4 ms | 1.15× |
| game_coroutines | 23.8 ms | 6.3 ms | 3.79× | 25.6 ms | 6.2 ms | 3.84× |
| game_duplicate | 19.4 ms | 19.1 ms | 1.01× | 22.4 ms | 20.6 ms | 0.94× |
| game_lambdas | 24.0 ms | 16.9 ms | 1.42× | 26.9 ms | 21.7 ms | 1.11× |
| game_self_lambdas | 23.1 ms | 13.7 ms | 1.68× | 24.6 ms | 19.2 ms | 1.20× |
| game_variant_utilities | 47.4 ms | 6.7 ms | 7.04× | 52.5 ms | 7.1 ms | 6.69× |
| engine_variant_args | 29.8 ms | 20.3 ms | 1.47× | 33.0 ms | 25.7 ms | 1.16× |
| game_await | 13.6 ms | 17.2 ms | 0.79× | 15.9 ms | 19.5 ms | 0.70× |
| game_self_args | 18.7 ms | 9.1 ms | 2.06× | 22.4 ms | 11.6 ms | 1.61× |
| game_member_lines | 29.1 ms | 5.0 ms | 5.86× | 33.8 ms | 5.6 ms | 5.18× |
| game_untyped_values | 45.2 ms | 11.7 ms | 3.87× | 49.7 ms | 14.7 ms | 3.08× |
| game_setters | 26.7 ms | 6.5 ms | 4.08× | 31.9 ms | 7.8 ms | 3.41× |
| game_instances | 29.2 ms | 16.8 ms | 1.74× | 33.1 ms | 23.2 ms | 1.26× |
| game_script_values | 17.8 ms | 9.7 ms | 1.84× | 21.0 ms | 13.7 ms | 1.31× |
| engine_defaults | 18.2 ms | 13.7 ms | 1.33× | 18.8 ms | 15.0 ms | 1.21× |
| engine_heap_results | 93.1 ms | 68.8 ms | 1.35× | 93.8 ms | 80.6 ms | 1.15× |
| game_folded_constants | 225.9 ms | 12.9 ms | 17.52× | 230.7 ms | 13.0 ms | 17.38× |
| game_folded_divisors | 81.0 ms | 6.9 ms | 11.81× | 84.0 ms | 6.8 ms | 11.88× |
| game_packed_temporaries | 18.2 ms | 5.9 ms | 3.07× | 19.6 ms | 7.0 ms | 2.59× |
| game_typed_checks | 17.0 ms | 4.5 ms | 3.79× | 17.5 ms | 6.1 ms | 2.80× |
| game_scripted_props | 81.3 ms | 35.5 ms | 2.29× | 98.4 ms | 48.6 ms | 1.67× |
| game_sieve | 1364.4 ms | 155.2 ms | 8.79× | 1396.9 ms | 178.6 ms | 7.64× |
| game_sieve_untyped | 1838.6 ms | 883.2 ms | 2.08× | 1947.1 ms | 991.0 ms | 1.86× |
| game_sieve_array | 1315.7 ms | 140.4 ms | 9.37× | 1414.0 ms | 142.6 ms | 9.23× |
| untyped_len | 67.4 ms | 23.2 ms | 2.90× | 72.9 ms | 25.2 ms | 2.68× |
| game_untyped_filter | 99.2 ms | 14.5 ms | 6.86× | 106.2 ms | 14.7 ms | 6.75× |
| game_untyped_counts | 63.5 ms | 3.7 ms | 17.20× | 68.3 ms | 4.3 ms | 14.59× |
| game_untyped_clamps | 74.0 ms | 2.5 ms | 29.83× | 83.0 ms | 2.5 ms | 29.47× |
| game_untyped_int_utilities | 31.9 ms | 6.1 ms | 5.26× | 36.8 ms | 7.1 ms | 4.50× |
| game_untyped_vectors | 43.8 ms | 5.4 ms | 8.09× | 46.0 ms | 5.4 ms | 8.13× |
| game_untyped_packed_loops | 76.1 ms | 57.2 ms | 1.33× | 84.2 ms | 62.5 ms | 1.22× |
| grit_sum_to | 169.1 ms | 0.0 ms | 3382.30× | 165.3 ms | 0.0 ms | 3382.30× |
| grit_collatz_steps | 1324.6 ms | 70.8 ms | 18.70× | 1319.7 ms | 70.7 ms | 18.73× |
| grit_count_primes | 202.5 ms | 8.0 ms | 25.46× | 209.6 ms | 6.6 ms | 30.82× |
| grit_mandelbrot | 365.1 ms | 24.0 ms | 15.22× | 378.8 ms | 24.0 ms | 15.20× |
| grit_particles | 37.5 ms | 7.8 ms | 4.82× | 40.1 ms | 9.0 ms | 4.17× |
| grit_build_text | 19.2 ms | 17.3 ms | 1.11× | 21.5 ms | 18.9 ms | 1.01× |
| grit_count_keys | 83.7 ms | 26.2 ms | 3.19× | 98.2 ms | 27.9 ms | 3.00× |
| grit_spawn_nodes | 21.1 ms | 20.1 ms | 1.05× | 25.5 ms | 25.4 ms | 0.83× |
| grit_node_properties | 82.7 ms | 53.2 ms | 1.55× | 93.6 ms | 67.4 ms | 1.23× |
| grit_self_properties | 81.9 ms | 47.0 ms | 1.75× | 83.5 ms | 55.1 ms | 1.49× |

"Interpreted, extensions" is the interpreted game on the template with
Extensions Support, which every game with a GDExtension of its own ships on.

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


## Latest figures before the work of 2026-12-16

The table that stood at the top of this file before the work below (nine
runs each, same machine). The web figures of that time are in
[the history](benchmarks-history.md#web-exports-before-linking-2026-12-15).

Release exports on Godot 4.8 stable, measured 2026-12-13 14:45 GMT:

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

## Untyped objects, engine results, await, and the web (2026-12-16)

Work since the table above, rc4.5 and rc5 (see the
[changelog](../CHANGELOG.md)). Before and after are of the last round's
changes, from an interleaved run of fifteen on macOS:

- **Untyped locals holding an object of one type** read and write its
  properties and its script's variables directly: script_engine_props 15.0
  to 8.5 ms.
- **Engine results held on the heap** (Array, Dictionary, NodePath) are
  written straight into place: engine_heap_results 38.7 to 30.2 ms.
- **`await`** sets up its state with less work: game_await 8.8 to 8.4 ms.
- **Typed containers of script classes** are checked in one engine call
  (rc4.5): game_typed_checks 8.6 to 1.8 ms between the two tables.
- **Release web exports are linked into the engine**: battle-board's matches
  take 9.5 s where they took 11.3 s beside it.

In that run game_callables (4.1 to 4.4 ms) and game_setters (2.3 to 2.4 ms)
moved the other way on identical machine code, which now sits at other
addresses. Every desktop benchmark stays faster compiled than interpreted.
