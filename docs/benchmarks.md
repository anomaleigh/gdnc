# Benchmarks

How much faster a GDNC-compiled game runs than the same game interpreted,
measured on what players run: release exports (requirements.md §6.6).

## Latest: release exports

Written by `python3 tools/bench.py --write docs/benchmarks.md`.
Times are of later calls, once settled ([method](#method)).

**5.1× faster on average** (geometric mean of every benchmark but
grit_sum_to, which takes no measurable time compiled). By category (§6.6):

- **Typed maths** (typed_int, typed_float, typed_calls, vector_math,
  indexing, typed_builtin): 2.1–16× faster than the interpreter.
- **Untyped logic** (untyped_logic, dynamic_calls, untyped_containers):
  3.3–5.1× faster. In release builds a call by name on an object with a
  compiled script calls its method directly (dynamic_calls).
- **Signals into script methods** (signal_dispatch): 2.1× faster.
- **Engine-heavy code** (node_properties, engine_calls): 1.4–1.8× faster.
  Engine properties are read and written through their getters and
  setters directly where that is exactly what the lookup by name would do
  (no `_get`/`_set` on the object's script), and release builds call
  engine methods without re-validating the object, as the interpreter's
  release build does. Most of the remaining time is in the engine itself.
  Engine properties of an object whose own script is compiled
  (script_engine_props) are 2.2× faster, with the object in an untyped
  local that only ever holds one type; reached through a variable of their
  engine class (game_scripted_props), 2.2×.
- **Game-shaped code** (the `game_*` benchmarks: script-typed members and
  calls, copies, typed arrays, conversions, loops, `match`, values built
  from components, helper functions, members by name, Strings, grid
  maths, packed arrays, names compared, constant text passed to
  functions, 3D maths, user-interface text,
  objects checked for validity, methods through a class hierarchy,
  rectangles, directions and bases changed by their own methods, a
  packed array kept from a function's result, a typed Array of a script
  class taken from an untyped value): 1.7–53× faster. The least gain is
  where most of the time is the engine's own work: user-interface text and
  names passed to and from the engine (game_ui, 1.67×) and Strings copied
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
  1.16–7.1× faster. The least gain is a scripted node duplicated
  (game_duplicate, 1.16×), mostly the engine's own copying.
- **Patterns a second look at the compiled output found** (lambdas made
  and passed to filter() and others, lambdas reading their object's
  members, utility functions taking Variants, engine methods taking or
  returning Variants, an await resumed by a signal, `self` and a method
  used as values, members read over several lines, untyped values,
  members set directly and by name, objects made and dropped, a class held
  in a variable, engine methods given their defaults, Arrays and Dictionaries the engine
  returns): 1.14–11× faster.
  The least gain is a coroutine suspended and resumed by a signal
  (game_await, 1.14×), mostly the engine's signal and Callable work, and
  engine methods given their defaults (engine_defaults, 1.29×), mostly the
  engine's own work.
- **Constants Godot folds** (game_folded_constants, game_folded_divisors:
  math functions and `**` of constants): 22–41× faster. Their value can
  depend on the machine, so compiled code computes them once on the
  device, as the interpreter does when it loads the script.
- **A sieve of Eratosthenes** (primes up to 20,000,000 in packed arrays,
  as a user wrote one to compare GDNC with C++): typed (game_sieve)
  30× faster, untyped (game_sieve_untyped) 10× faster. Typed, the loops
  are plain machine arithmetic, and a packed array only its function holds
  is read and written in place for the whole loop. Untyped, every
  operation checks the types of its values at run time, as GDScript's
  must, but the type of a packed array is checked once per loop, and an
  untyped array filled only with ints is looped over as ints.
  game_sieve_array, the same count written as a textbook segmented sieve
  often is (marks in an `Array[bool]`, segments of √20,000,000, members
  for the primes and the count), is 18× faster: a typed local array that
  never leaves its function is held as plain values, bools here, where
  GDScript keeps each mark as a whole Variant and checks every write to
  it (read-only, shared, of type bool), and its loops check their range
  against the array once, not at every mark.
- **Untyped code** (untyped locals as code often has them: an audio-style
  filter, loops over untyped counts indexing a packed array, game state
  kept in range with `clamp()`, `lerp()`, `max()` and `min()`, int and
  float utility functions given untyped values, movement with vector
  locals; `len()` of untyped values; untyped loops over packed
  arrays and a String): 1.58–42× faster (game_untyped_filter 14×,
  game_untyped_counts 27×, game_untyped_clamps 42×,
  game_untyped_int_utilities 8.6×, game_untyped_vectors 5.4×,
  untyped_len 3.2×). The least gain is untyped loops over packed
  arrays and a String (game_untyped_packed_loops, 1.58×): in loops over
  Strings and PackedStringArrays each element is still a String copied as
  the interpreter copies it.
  An untyped local whose every value has one type (an int, a float, a
  bool, a vector, a Color...) is compiled as if declared with that type,
  wherever GDScript's own rules give the same result.
- **Grit's benchmarks** (the `grit_*` benchmarks, ported unchanged from
  [Grit](https://github.com/DasDarki/grit) with its inputs): 1.10–28×
  faster; `grit_sum_to` is reduced to a formula by the C++ compiler. See
  [the history](benchmarks-history.md#grits-benchmarks-and-what-they-led-to-2026-11-30)
  for a comparison with Grit's published times.
- **Real projects** (`tools/real_projects_check.py`, release exports):
  battle-board's seeded computer-against-computer matches run 5.82× faster
  compiled (the board AI 5.79×, the fight AI 6.59×, the fight simulation
  7.15×).

Machine: Apple M4 (macOS). Godot 4.8.stable, measured 2026-12-18 05:05 GMT.

<!-- release results -->

| Benchmark | Interpreted | Compiled | Speed-up |
| --- | ---: | ---: | ---: |
| typed_int | 63.6 ms | 4.0 ms | 15.73× |
| typed_float | 42.2 ms | 4.9 ms | 8.54× |
| untyped_logic | 79.4 ms | 20.8 ms | 3.81× |
| vector_math | 17.6 ms | 8.4 ms | 2.10× |
| node_properties | 15.8 ms | 8.7 ms | 1.81× |
| engine_calls | 9.2 ms | 6.7 ms | 1.38× |
| typed_builtin | 8.8 ms | 2.6 ms | 3.36× |
| indexing | 30.9 ms | 1.9 ms | 16.44× |
| dynamic_calls | 14.6 ms | 2.8 ms | 5.14× |
| signal_dispatch | 34.9 ms | 16.4 ms | 2.13× |
| typed_calls | 45.0 ms | 2.7 ms | 16.40× |
| game_members | 8.7 ms | 0.5 ms | 16.53× |
| game_copies | 4.4 ms | 1.4 ms | 3.15× |
| game_typed_arrays | 20.1 ms | 0.4 ms | 53.47× |
| game_typed_paths | 7.0 ms | 1.6 ms | 4.36× |
| game_object_calls | 31.8 ms | 2.7 ms | 11.63× |
| game_conversions | 23.6 ms | 7.3 ms | 3.24× |
| game_loops | 25.0 ms | 5.9 ms | 4.21× |
| game_match | 55.7 ms | 2.0 ms | 28.35× |
| game_values | 22.3 ms | 5.0 ms | 4.43× |
| game_helpers | 130.5 ms | 13.0 ms | 10.01× |
| game_untyped_members | 27.0 ms | 5.5 ms | 4.94× |
| game_strings | 26.1 ms | 11.9 ms | 2.19× |
| game_grid | 19.6 ms | 0.4 ms | 51.64× |
| game_packed | 20.1 ms | 2.1 ms | 9.66× |
| game_names | 26.6 ms | 8.4 ms | 3.16× |
| game_text_arguments | 45.1 ms | 5.6 ms | 8.00× |
| game_vectors | 11.9 ms | 1.1 ms | 10.68× |
| game_shape_methods | 17.4 ms | 1.3 ms | 13.17× |
| game_ui | 9.9 ms | 5.9 ms | 1.67× |
| game_validity | 59.4 ms | 16.6 ms | 3.58× |
| game_object_compare | 31.8 ms | 8.9 ms | 3.57× |
| game_hierarchy | 36.7 ms | 7.5 ms | 4.89× |
| dict_string_keys | 13.6 ms | 4.6 ms | 2.94× |
| dict_name_keys | 7.3 ms | 2.5 ms | 2.95× |
| dict_typed | 12.6 ms | 4.5 ms | 2.82× |
| dict_iterate | 6.7 ms | 2.6 ms | 2.61× |
| dict_get_default | 46.3 ms | 12.1 ms | 3.82× |
| untyped_containers | 35.9 ms | 10.9 ms | 3.30× |
| script_engine_props | 18.4 ms | 8.4 ms | 2.18× |
| engine_object_calls | 10.7 ms | 4.2 ms | 2.54× |
| game_autoloads | 14.3 ms | 3.7 ms | 3.92× |
| game_spawn | 12.5 ms | 3.0 ms | 4.24× |
| game_typed_literals | 18.3 ms | 6.9 ms | 2.67× |
| game_typed_loops | 11.0 ms | 2.6 ms | 4.30× |
| game_utilities | 28.4 ms | 4.0 ms | 7.06× |
| game_callables | 9.2 ms | 4.1 ms | 2.27× |
| game_casts | 9.6 ms | 4.4 ms | 2.17× |
| game_coroutines | 14.4 ms | 2.9 ms | 4.93× |
| game_duplicate | 9.8 ms | 8.4 ms | 1.16× |
| game_lambdas | 14.1 ms | 7.4 ms | 1.90× |
| game_self_lambdas | 10.6 ms | 4.5 ms | 2.38× |
| game_variant_utilities | 20.4 ms | 2.7 ms | 7.70× |
| engine_variant_args | 14.8 ms | 9.1 ms | 1.62× |
| game_await | 9.4 ms | 8.2 ms | 1.14× |
| game_self_args | 10.6 ms | 2.7 ms | 3.98× |
| game_member_lines | 18.4 ms | 1.7 ms | 10.67× |
| game_untyped_values | 25.1 ms | 5.0 ms | 5.02× |
| game_setters | 15.4 ms | 2.3 ms | 6.63× |
| game_instances | 20.9 ms | 12.0 ms | 1.74× |
| game_script_values | 13.1 ms | 4.7 ms | 2.80× |
| engine_defaults | 12.4 ms | 9.6 ms | 1.29× |
| engine_heap_results | 52.3 ms | 30.0 ms | 1.74× |
| game_folded_constants | 109.5 ms | 2.7 ms | 40.59× |
| game_folded_divisors | 43.9 ms | 2.0 ms | 22.04× |
| game_packed_temporaries | 10.6 ms | 2.3 ms | 4.66× |
| game_typed_checks | 9.8 ms | 1.8 ms | 5.48× |
| game_scripted_props | 33.2 ms | 15.4 ms | 2.16× |
| game_sieve | 727.6 ms | 24.5 ms | 29.72× |
| game_sieve_untyped | 1130.1 ms | 109.8 ms | 10.29× |
| game_sieve_array | 911.3 ms | 50.2 ms | 18.16× |
| untyped_len | 45.1 ms | 14.1 ms | 3.19× |
| game_untyped_filter | 60.7 ms | 4.3 ms | 13.96× |
| game_untyped_counts | 35.2 ms | 1.3 ms | 27.26× |
| game_untyped_clamps | 35.0 ms | 0.8 ms | 41.98× |
| game_untyped_int_utilities | 18.4 ms | 2.1 ms | 8.60× |
| game_untyped_vectors | 20.2 ms | 3.8 ms | 5.38× |
| game_untyped_packed_loops | 51.4 ms | 32.6 ms | 1.58× |
| grit_sum_to | 100.8 ms | < 0.1 ms | > 1008× |
| grit_collatz_steps | 762.8 ms | 27.2 ms | 28.07× |
| grit_count_primes | 109.2 ms | 4.9 ms | 22.34× |
| grit_mandelbrot | 189.5 ms | 9.3 ms | 20.42× |
| grit_particles | 19.0 ms | 2.5 ms | 7.65× |
| grit_build_text | 11.9 ms | 9.8 ms | 1.22× |
| grit_count_keys | 48.2 ms | 12.8 ms | 3.77× |
| grit_spawn_nodes | 14.1 ms | 12.8 ms | 1.10× |
| grit_node_properties | 44.2 ms | 23.0 ms | 1.92× |
| grit_self_properties | 29.6 ms | 18.0 ms | 1.64× |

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

Measured 2026-12-17 on Godot 4.8 stable, in headless Chrome 159 on an M4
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

A browser starts each function in code it compiled quickly and moves to
optimised code while the game runs, so a first call can take longer than
later ones, interpreted and compiled alike. Release exports run long loops
in batches, so that optimised code takes over while a loop is running, not
only at the next call. The table gives both.

Over the benchmarks (geometric mean of all but grit_sum_to, which takes no
measurable time compiled), compiled code linked in is 5.1× faster on the
first call and 5.3× on later ones (5.1× and 5.3× with threads), and beside
the engine 4.4× and 4.6×. Linked in, on later calls, typed maths is 2.6–22×
faster, untyped logic 3.5–5.6×, signals into script methods 2.2× and
engine-heavy code 1.1–2.5×.

Other browsers, linked in, measured 2026-12-17 the same way (`--batches
--browser safari` and `firefox`), each against the interpreted game in the
same browser:

| Browser | First call, no threads | With threads | Later calls, no threads | With threads |
| --- | ---: | ---: | ---: | ---: |
| Safari 27.3 | 4.6× | 4.5× | 6.0× | 5.6× |
| Firefox 162 (Linux, in a container) | 3.9× | 4.0× | 4.3× | 4.3× |

Multipliers compare two builds on one platform: they do not compare the web
with macOS. A sieve in an `Array[bool]` (game_sieve_array) takes 50 ms
compiled on both, 26× faster than interpreted on the web and 18× on macOS.

**Code that mostly calls the engine** gains least, as on desktop, since
most of its time is the engine's own work: `await` on a signal
(game_await), nodes created and added one by one (grit_spawn_nodes), a
scripted node duplicated (game_duplicate). The table has their figures.

**Download size.** battle-board (140 scripts), single-threaded, gzipped:
13.2 MB of WebAssembly linked in, 14.2 MB beside the engine, and 9.6 MB
interpreted.

Single-threaded (Godot's default for web exports), median of five, linked
into the engine except where the last two columns say beside:

| Benchmark | First call, interpreted | Compiled | Speed-up | Later calls, interpreted | Compiled | Speed-up | Beside, later calls | Speed-up |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| typed_int | 271.7 ms | 7.1 ms | 38.32× | 108.6 ms | 6.8 ms | 15.95× | 6.8 ms | 15.95× |
| typed_float | 218.7 ms | 5.6 ms | 39.20× | 78.9 ms | 5.3 ms | 14.91× | 5.3 ms | 14.77× |
| untyped_logic | 129.1 ms | 38.5 ms | 3.35× | 132.0 ms | 37.8 ms | 3.49× | 35.3 ms | 3.74× |
| vector_math | 79.9 ms | 11.2 ms | 7.11× | 29.2 ms | 11.1 ms | 2.64× | 11.5 ms | 2.55× |
| node_properties | 57.4 ms | 14.5 ms | 3.97× | 27.1 ms | 10.9 ms | 2.48× | 21.0 ms | 1.29× |
| engine_calls | 37.4 ms | 15.6 ms | 2.39× | 16.0 ms | 14.4 ms | 1.11× | 21.1 ms | 0.76× |
| typed_builtin | 38.2 ms | 4.9 ms | 7.80× | 14.3 ms | 3.4 ms | 4.18× | 6.4 ms | 2.24× |
| indexing | 58.4 ms | 4.4 ms | 13.22× | 51.5 ms | 4.0 ms | 12.89× | 4.8 ms | 10.84× |
| dynamic_calls | 22.1 ms | 4.8 ms | 4.58× | 20.3 ms | 3.6 ms | 5.61× | 6.6 ms | 3.07× |
| signal_dispatch | 66.2 ms | 31.9 ms | 2.08× | 64.1 ms | 29.2 ms | 2.19× | 40.4 ms | 1.59× |
| typed_calls | 70.2 ms | 3.2 ms | 21.93× | 65.7 ms | 2.9 ms | 22.34× | 2.9 ms | 22.34× |
| game_members | 24.6 ms | 1.7 ms | 14.12× | 13.9 ms | 0.9 ms | 15.07× | 1.0 ms | 14.07× |
| game_copies | 7.5 ms | 4.2 ms | 1.80× | 6.2 ms | 1.9 ms | 3.32× | 2.6 ms | 2.36× |
| game_typed_arrays | 106.0 ms | 2.0 ms | 54.09× | 33.0 ms | 1.6 ms | 20.54× | 1.9 ms | 17.67× |
| game_typed_paths | 11.5 ms | 2.7 ms | 4.30× | 11.2 ms | 2.2 ms | 5.22× | 2.1 ms | 5.25× |
| game_object_calls | 55.8 ms | 5.8 ms | 9.67× | 52.8 ms | 4.9 ms | 10.67× | 5.0 ms | 10.64× |
| game_conversions | 46.9 ms | 7.5 ms | 6.28× | 48.5 ms | 7.1 ms | 6.80× | 7.1 ms | 6.80× |
| game_loops | 38.5 ms | 8.3 ms | 4.60× | 40.1 ms | 7.9 ms | 5.07× | 8.6 ms | 4.66× |
| game_match | 266.2 ms | 5.7 ms | 46.33× | 97.7 ms | 4.6 ms | 21.16× | 4.5 ms | 21.73× |
| game_values | 113.9 ms | 8.5 ms | 13.43× | 39.6 ms | 8.2 ms | 4.85× | 8.4 ms | 4.71× |
| game_helpers | 283.4 ms | 25.3 ms | 11.20× | 215.2 ms | 25.1 ms | 8.57× | 30.1 ms | 7.14× |
| game_untyped_members | 49.7 ms | 24.9 ms | 2.00× | 49.0 ms | 23.6 ms | 2.08× | 27.5 ms | 1.78× |
| game_strings | 47.6 ms | 21.7 ms | 2.19× | 47.0 ms | 20.4 ms | 2.31× | 20.7 ms | 2.27× |
| game_grid | 35.6 ms | 1.2 ms | 29.27× | 35.1 ms | 1.0 ms | 36.79× | 1.2 ms | 28.56× |
| game_packed | 38.5 ms | 4.3 ms | 9.02× | 38.3 ms | 3.7 ms | 10.40× | 4.3 ms | 8.94× |
| game_names | 45.1 ms | 18.8 ms | 2.40× | 44.8 ms | 18.1 ms | 2.48× | 20.1 ms | 2.24× |
| game_vectors | 22.8 ms | 2.1 ms | 10.83× | 22.0 ms | 1.3 ms | 16.46× | 1.2 ms | 17.79× |
| game_shape_methods | 26.3 ms | 3.0 ms | 8.61× | 26.2 ms | 2.5 ms | 10.47× | 2.7 ms | 9.55× |
| game_ui | 20.4 ms | 13.8 ms | 1.47× | 18.2 ms | 10.6 ms | 1.72× | 12.4 ms | 1.47× |
| game_validity | 98.6 ms | 27.2 ms | 3.62× | 95.5 ms | 24.8 ms | 3.85× | 35.9 ms | 2.66× |
| game_object_compare | 41.6 ms | 14.3 ms | 2.91× | 41.2 ms | 12.9 ms | 3.20× | 13.6 ms | 3.03× |
| game_hierarchy | 66.0 ms | 11.6 ms | 5.68× | 65.1 ms | 10.6 ms | 6.15× | 10.5 ms | 6.20× |
| dict_string_keys | 24.9 ms | 7.9 ms | 3.17× | 24.0 ms | 6.8 ms | 3.55× | 6.9 ms | 3.47× |
| dict_name_keys | 13.1 ms | 5.5 ms | 2.36× | 13.2 ms | 4.9 ms | 2.68× | 5.2 ms | 2.52× |
| dict_typed | 23.6 ms | 7.2 ms | 3.29× | 22.7 ms | 6.4 ms | 3.55× | 6.9 ms | 3.31× |
| dict_iterate | 11.2 ms | 6.3 ms | 1.79× | 10.9 ms | 5.2 ms | 2.11× | 5.2 ms | 2.12× |
| dict_get_default | 64.9 ms | 20.1 ms | 3.23× | 63.0 ms | 19.1 ms | 3.29× | 21.0 ms | 3.00× |
| untyped_containers | 68.5 ms | 19.6 ms | 3.49× | 69.2 ms | 18.7 ms | 3.71× | 20.4 ms | 3.39× |
| script_engine_props | 41.8 ms | 14.7 ms | 2.85× | 43.0 ms | 13.5 ms | 3.19× | 20.9 ms | 2.06× |
| engine_object_calls | 21.5 ms | 12.6 ms | 1.70× | 20.7 ms | 11.1 ms | 1.87× | 13.7 ms | 1.52× |
| game_autoloads | 25.4 ms | 5.3 ms | 4.78× | 25.2 ms | 4.5 ms | 5.64× | 4.9 ms | 5.11× |
| game_spawn | 19.3 ms | 6.5 ms | 2.96× | 18.1 ms | 4.3 ms | 4.17× | 5.0 ms | 3.61× |
| game_typed_literals | 26.9 ms | 19.6 ms | 1.37× | 25.7 ms | 17.8 ms | 1.44× | 23.1 ms | 1.11× |
| game_typed_loops | 15.8 ms | 5.8 ms | 2.73× | 15.4 ms | 4.5 ms | 3.43× | 6.4 ms | 2.39× |
| game_utilities | 47.4 ms | 4.0 ms | 11.99× | 46.1 ms | 3.8 ms | 12.17× | 3.8 ms | 12.17× |
| game_callables | 19.5 ms | 11.2 ms | 1.73× | 19.1 ms | 9.1 ms | 2.10× | 13.4 ms | 1.43× |
| game_casts | 16.4 ms | 8.0 ms | 2.05× | 16.4 ms | 6.6 ms | 2.51× | 8.2 ms | 2.00× |
| game_coroutines | 23.3 ms | 6.3 ms | 3.71× | 23.5 ms | 4.4 ms | 5.37× | 4.6 ms | 5.08× |
| game_duplicate | 19.0 ms | 18.8 ms | 1.01× | 15.7 ms | 14.0 ms | 1.12× | 16.0 ms | 0.98× |
| game_lambdas | 23.8 ms | 15.9 ms | 1.50× | 22.8 ms | 13.3 ms | 1.71× | 18.2 ms | 1.26× |
| game_self_lambdas | 22.8 ms | 11.2 ms | 2.05× | 22.7 ms | 10.2 ms | 2.23× | 17.2 ms | 1.32× |
| game_variant_utilities | 55.0 ms | 4.2 ms | 13.17× | 54.9 ms | 3.1 ms | 17.41× | 3.2 ms | 16.93× |
| engine_variant_args | 29.7 ms | 20.2 ms | 1.47× | 28.2 ms | 18.3 ms | 1.54× | 22.5 ms | 1.25× |
| game_await | 13.7 ms | 16.8 ms | 0.81× | 12.2 ms | 11.8 ms | 1.03× | 15.4 ms | 0.79× |
| game_self_args | 18.4 ms | 7.7 ms | 2.40× | 17.9 ms | 6.4 ms | 2.80× | 8.8 ms | 2.04× |
| game_member_lines | 28.6 ms | 5.0 ms | 5.70× | 28.8 ms | 2.7 ms | 10.70× | 3.0 ms | 9.74× |
| game_untyped_values | 45.4 ms | 9.5 ms | 4.78× | 45.0 ms | 8.8 ms | 5.14× | 11.4 ms | 3.94× |
| game_setters | 26.8 ms | 6.6 ms | 4.09× | 27.5 ms | 4.6 ms | 6.03× | 5.6 ms | 4.90× |
| game_instances | 29.2 ms | 16.3 ms | 1.79× | 27.4 ms | 14.3 ms | 1.91× | 20.7 ms | 1.32× |
| game_script_values | 17.8 ms | 9.3 ms | 1.90× | 17.9 ms | 7.1 ms | 2.53× | 10.4 ms | 1.72× |
| engine_defaults | 18.0 ms | 13.0 ms | 1.39× | 16.3 ms | 11.0 ms | 1.48× | 12.1 ms | 1.35× |
| engine_heap_results | 88.1 ms | 57.5 ms | 1.53× | 84.8 ms | 50.5 ms | 1.68× | 62.5 ms | 1.36× |
| game_folded_constants | 227.7 ms | 4.8 ms | 46.95× | 228.4 ms | 4.2 ms | 55.03× | 3.0 ms | 76.37× |
| game_folded_divisors | 81.2 ms | 2.3 ms | 34.78× | 81.7 ms | 2.0 ms | 40.23× | 2.0 ms | 40.33× |
| game_packed_temporaries | 17.8 ms | 4.3 ms | 4.15× | 17.9 ms | 3.1 ms | 5.75× | 4.1 ms | 4.41× |
| game_typed_checks | 16.9 ms | 3.5 ms | 4.79× | 16.8 ms | 2.7 ms | 6.24× | 3.8 ms | 4.36× |
| game_scripted_props | 81.5 ms | 30.0 ms | 2.72× | 81.5 ms | 29.1 ms | 2.81× | 39.3 ms | 2.07× |
| game_sieve | 1361.5 ms | 104.9 ms | 12.98× | 1366.8 ms | 113.8 ms | 12.01× | 123.2 ms | 11.10× |
| game_sieve_untyped | 1848.4 ms | 673.3 ms | 2.75× | 1858.1 ms | 659.2 ms | 2.82× | 647.1 ms | 2.87× |
| game_sieve_array | 1319.9 ms | 52.6 ms | 25.11× | 1327.1 ms | 50.4 ms | 26.34× | 50.8 ms | 26.13× |
| untyped_len | 68.0 ms | 23.0 ms | 2.96× | 67.2 ms | 19.1 ms | 3.51× | 19.9 ms | 3.38× |
| game_untyped_filter | 97.4 ms | 14.6 ms | 6.67× | 98.8 ms | 6.9 ms | 14.27× | 9.7 ms | 10.23× |
| game_untyped_counts | 61.8 ms | 2.8 ms | 22.39× | 62.8 ms | 2.4 ms | 26.68× | 2.8 ms | 22.77× |
| game_untyped_clamps | 76.7 ms | 1.3 ms | 60.14× | 78.7 ms | 0.8 ms | 104.94× | 0.8 ms | 104.25× |
| game_untyped_int_utilities | 33.6 ms | 4.1 ms | 8.15× | 32.6 ms | 3.0 ms | 11.03× | 4.2 ms | 7.85× |
| game_untyped_vectors | 43.8 ms | 5.4 ms | 8.12× | 43.3 ms | 5.2 ms | 8.33× | 5.2 ms | 8.36× |
| game_untyped_packed_loops | 76.5 ms | 57.9 ms | 1.32× | 76.4 ms | 49.5 ms | 1.54× | 51.7 ms | 1.48× |
| grit_sum_to | 169.2 ms | < 0.1 ms | > 1692× | 169.3 ms | < 0.1 ms | > 1693× | < 0.1 ms | > 1693× |
| grit_collatz_steps | 1331.4 ms | 35.5 ms | 37.51× | 1318.8 ms | 35.3 ms | 37.38× | 35.3 ms | 37.40× |
| grit_count_primes | 204.4 ms | 4.8 ms | 42.98× | 203.1 ms | 4.6 ms | 44.29× | 4.6 ms | 44.29× |
| grit_mandelbrot | 369.7 ms | 10.4 ms | 35.39× | 366.3 ms | 9.6 ms | 38.16× | 9.8 ms | 37.36× |
| grit_particles | 37.5 ms | 5.7 ms | 6.63× | 36.7 ms | 4.4 ms | 8.28× | 5.1 ms | 7.21× |
| grit_build_text | 19.8 ms | 14.6 ms | 1.36× | 17.0 ms | 11.1 ms | 1.53× | 13.8 ms | 1.23× |
| grit_count_keys | 81.1 ms | 21.7 ms | 3.74× | 84.5 ms | 21.4 ms | 3.96× | 22.3 ms | 3.79× |
| grit_spawn_nodes | 20.5 ms | 20.3 ms | 1.01× | 18.7 ms | 17.1 ms | 1.09× | 21.7 ms | 0.86× |
| grit_node_properties | 85.2 ms | 46.8 ms | 1.82× | 83.7 ms | 44.6 ms | 1.88× | 55.4 ms | 1.51× |
| grit_self_properties | 82.6 ms | 38.3 ms | 2.16× | 82.3 ms | 36.4 ms | 2.26× | 56.3 ms | 1.46× |

## Method

`python3 tools/bench.py` exports `tests/bench` for macOS in
release twice: interpreted (Godot's stock release template, scripts as
GDScript) and compiled (the GDNC export plugin). Each app runs five times,
interpreted and compiled runs alternating so that drift in the machine's
speed falls on both, and calls every benchmark six times per run. The
desktop table shows the median of the later calls: the first differs little
there (a geometric mean of 4.80× on the first call, 4.82× on later ones).
The web table shows both. Every call's result must be identical in both
builds (compared on each build's first run), or the run fails. Tables before
2026-12-16 timed one call per run.

# History

The figures before the latest, and what changed since. Every earlier
measurement, newest first, is in [benchmarks-history.md](benchmarks-history.md),
with the work behind each speed-up (code placement among it).

## Since 1.0.0-rc6 (2026-12-18)

The work below, with release exports' `Rect2.has_point()` calling the
engine's code directly, compared with 1.0.0-rc6's compiler and runtime:
`bench.py --ab` (nine alternating runs) on the Mac, and linked web
exports built by the same steps on both sides in headless Chrome (three
alternating pairs, with and without threads). Every benchmark gave the
same answers. The geometric mean rose from 4.8× to 5.1× the
interpreter's speed.

| Settled time | macOS | Web, threads | Web, no threads |
| --- | ---: | ---: | ---: |
| game_sieve_untyped | −71.5% | −66.0% | −66.4% |
| game_sieve | −60.9% | −39.3% | −46.2% |
| game_typed_literals | −43.4% | −48.4% | −48.8% |
| game_untyped_members | −39.7% | −56.2% | −60.0% |
| game_typed_arrays | −18.8% | −59.8% | −55.7% |
| game_shape_methods | −16.2% | −3.9% | −7.6% |
| engine_object_calls | −9.6% | −12.6% | −4.6% |
| engine_calls | −8.5% | −3.7% | −4.0% |
| game_untyped_packed_loops | −7.3% | −9.6% | −8.9% |
| game_text_arguments | −6.1% | −6.4% | −8.9% |

The benchmarks that moved the other way by more than 5 % (on the Mac
game_untyped_clamps, 0.7 to 0.8 ms; on the web game_callables,
untyped_len, game_strings, indexing, game_self_lambdas and
game_folded_constants in one mode) have the same emitted C++ as in
rc6 and call no runtime code that changed: code placement.


Replaying the release libraries from the previous comparison for eight
rounds, alternating which ran first, reproduced the losses on
game_text_arguments (4.4%) and game_typed_arrays (1.9%). The 2.5% loss
on game_strings reversed (1.8% faster).

Letting a read-only builtin method use a borrowed String saved 7.8% on
game_text_arguments in five alternating rounds. Extending private local
arrays to Vector2i then saved 19.8% on game_typed_arrays and 12.5% on
game_typed_literals in three rounds. The compiler still copies a String
if the callee writes it and leaves aliased arrays with the engine.

We also tested 16- and 32-byte loop alignment for generated macOS arm64
code. The first four-way comparison favoured 32 bytes. In six rounds
with each build running twice in each position, the two changes reduced
geometric mean time by 0.73% with normal alignment and 0.75% with
32 bytes. The latter added 32 KB and cost 4.8% on game_typed_paths.
We kept normal alignment.

A final six rounds rotated the original release library, the first
optimisation pass and both follow-up changes through all six orders.
All 88 results agreed. Relative to the first pass the follow-up reduced
geometric mean time by 0.83% across 87 measurable benchmarks. The three
target patterns improved in every round.

| Settled time | First pass vs original | Follow-up vs first pass | Both vs original |
| --- | ---: | ---: | ---: |
| game_text_arguments | +6.7% | −11.5% | −5.6% |
| game_typed_arrays | +2.9% | −22.3% | −20.0% |
| game_typed_literals | −30.1% | −17.1% | −42.1% |
| game_strings | −1.2% | +0.3% | −0.9% |
| game_sieve | −61.0% | −0.6% | −61.2% |
| game_sieve_untyped | −72.4% | +1.3% | −72.0% |
| game_untyped_members | −38.3% | −2.4% | −39.8% |
| engine_calls | −8.6% | +1.2% | −7.6% |
| engine_object_calls | −2.7% | −3.6% | −6.2% |
| Geometric mean | −3.88% | −0.83% | −4.68% |

The largest remaining desktop loss was game_typed_loops (+3.1% against
the first pass, +3.8% against the original). The follow-up also cost
2.7% on dict_iterate and 2.4% on typed_float in this comparison.
The linked game_typed_loops function moved but kept the same 1,519
ARM64 instruction mnemonics in order. Some data offsets changed too.

For the follow-up against the first pass in headless Chrome, three
alternating pairs in each order gave the same answers for every
benchmark. We discarded an interrupted batch before computing medians.

| Linked Web, settled time | Threaded | Single-threaded |
| --- | ---: | ---: |
| game_text_arguments | −8.1% | −10.2% |
| game_typed_arrays | −59.1% | −53.5% |
| game_typed_literals | −16.2% | −13.9% |
| game_self_lambdas | −4.6% | −4.1% |
| game_untyped_filter | −4.5% | −1.5% |
| untyped_len | +0.9% | −1.3% |
| game_setters | +4.5% | +0.1% |
| game_strings | +1.4% | +7.2% |
| game_shape_methods | −0.4% | +10.2% |
| Geometric mean | −1.24% | −1.46% |

Single-threaded game_shape_methods took longer in all six pairs
(median 2.553 to 2.813 ms). Its emitted C++ was unchanged, as was
game_strings. The cause of those losses remains open.

## Local arrays, member access and engine calls (2026-12-18)

Each row compares one change with the previous build on the Mac, in
three alternating rounds with the release template. Each round took the
median of five calls after a warm-up. The two untyped sieve results are
successive reductions in elapsed time and cannot be added.

| Change | Focused benchmark | Time saved |
| --- | --- | ---: |
| Reuse the size and data of a private packed array in scalar loops | game_sieve | 61.8% |
| Check the class of an untyped local loaded from a typed array | game_untyped_members | 38.2% |
| Infer integer iteration over a private array filled by append | game_sieve_untyped | 40.9% |
| Check the type of an untyped packed array once per loop | game_sieve_untyped | 47.8% |
| Build private scalar array literals directly | game_typed_literals | 40.4% |
| Inline cached method bind calls | engine_calls / engine_object_calls | 9.1% / 7.7% |
| Specialise comparisons with a String literal | game_untyped_packed_loops | 9.6% |

Extending the existing native range optimisation to packed arrays took
10.2% longer on game_sieve, so we dropped it. We also left the empty
literal path alone and kept repeatedly used dynamic keys boxed.

Five alternating full release runs against the starting compiler gave
the same answers on all 88 benchmarks. The geometric mean of settled
times fell 4.1% across the 87 measurable cases. The largest reductions
were game_sieve_untyped (72.3%), game_sieve (60.9%),
game_untyped_members (39.2%) and game_typed_literals (32.6%).
engine_calls and engine_object_calls took 7.1% and 6.8% less time.

Narrowing integer inference brought untyped_logic from a 5.1% loss to
0.5%. The largest remaining increases were game_text_arguments (4.2%),
game_typed_arrays (2.6%) and game_strings (2.5%). Each linked function
kept its instruction count and sequence of ARM64 mnemonics, but code
addresses and data offsets changed. That leaves placement as a possible
cause. The earlier 6.2% loss on typed_float did not repeat (1.8% faster).
Its four instructions were byte-identical. Replaying that loop at all
16 instruction offsets within a 64-byte block in shuffled order over
31 rounds gave 5.688 and 5.704 ms at the two observed offsets (56 and
8 bytes). That small difference does not explain the initial result.

For linked Web exports in headless Chrome, three alternating pairs
using the same development build and link steps on both sides gave
3.9% lower geometric mean time with threads and 4.2% lower without.
All 88 results matched in each mode. The largest losses were
game_untyped_filter (6.8% with threads) and game_self_lambdas (7.9%
without). untyped_len took 3.4% and 5.5% longer respectively.
An initial comparison using the packaged linker for the baseline
showed a 13.5% loss on threaded grit_particles. With the link steps
matched it ran 0.9% faster. The emitted C++ for that script was identical.

Against the interpreter, three alternating desktop release runs gave
4.97× settled and 5.03× on first calls. Monsters' frame-processing
measure was 1.64× faster and Battle Board's balance matches 5.77× faster.
These are comparisons with interpreted GDScript, separate from the
incremental improvements over the previous compiler above.


## Latest figures before the work of 2026-12-18

The figures of 1.0.0-rc6.

Machine: Apple M4 (macOS). Godot 4.8.stable, measured 2026-12-17 15:01 GMT.

| Benchmark | Interpreted | Compiled | Speed-up |
| --- | ---: | ---: | ---: |
| typed_int | 64.7 ms | 4.0 ms | 15.99× |
| typed_float | 43.4 ms | 5.0 ms | 8.73× |
| untyped_logic | 79.4 ms | 20.7 ms | 3.84× |
| vector_math | 17.6 ms | 8.4 ms | 2.11× |
| node_properties | 15.9 ms | 8.6 ms | 1.85× |
| engine_calls | 9.2 ms | 7.2 ms | 1.28× |
| typed_builtin | 8.3 ms | 2.6 ms | 3.15× |
| indexing | 29.5 ms | 1.9 ms | 15.63× |
| dynamic_calls | 14.5 ms | 2.8 ms | 5.22× |
| signal_dispatch | 35.1 ms | 16.2 ms | 2.16× |
| typed_calls | 44.7 ms | 2.7 ms | 16.28× |
| game_members | 8.7 ms | 0.5 ms | 16.41× |
| game_copies | 4.4 ms | 1.4 ms | 3.13× |
| game_typed_arrays | 20.2 ms | 0.5 ms | 43.62× |
| game_typed_paths | 7.1 ms | 1.6 ms | 4.32× |
| game_object_calls | 32.0 ms | 2.8 ms | 11.24× |
| game_conversions | 24.0 ms | 7.3 ms | 3.31× |
| game_loops | 25.2 ms | 5.9 ms | 4.23× |
| game_match | 55.6 ms | 2.1 ms | 25.95× |
| game_values | 22.4 ms | 5.1 ms | 4.39× |
| game_helpers | 131.1 ms | 13.1 ms | 9.99× |
| game_untyped_members | 27.0 ms | 9.1 ms | 2.97× |
| game_strings | 26.1 ms | 12.1 ms | 2.17× |
| game_grid | 19.7 ms | 0.4 ms | 52.41× |
| game_packed | 20.0 ms | 2.1 ms | 9.60× |
| game_names | 26.6 ms | 8.8 ms | 3.02× |
| game_text_arguments | 45.2 ms | 6.0 ms | 7.48× |
| game_vectors | 11.9 ms | 1.1 ms | 10.72× |
| game_shape_methods | 17.5 ms | 1.6 ms | 11.14× |
| game_ui | 10.0 ms | 6.1 ms | 1.62× |
| game_validity | 59.4 ms | 16.9 ms | 3.51× |
| game_object_compare | 31.9 ms | 8.9 ms | 3.58× |
| game_hierarchy | 36.9 ms | 7.5 ms | 4.92× |
| dict_string_keys | 13.6 ms | 4.6 ms | 2.97× |
| dict_name_keys | 7.4 ms | 2.5 ms | 2.92× |
| dict_typed | 12.6 ms | 4.4 ms | 2.86× |
| dict_iterate | 6.8 ms | 2.6 ms | 2.62× |
| dict_get_default | 46.2 ms | 12.2 ms | 3.78× |
| untyped_containers | 35.8 ms | 10.9 ms | 3.28× |
| script_engine_props | 18.6 ms | 8.5 ms | 2.19× |
| engine_object_calls | 10.8 ms | 4.6 ms | 2.32× |
| game_autoloads | 14.5 ms | 3.7 ms | 3.95× |
| game_spawn | 12.4 ms | 2.9 ms | 4.24× |
| game_typed_literals | 18.3 ms | 12.2 ms | 1.50× |
| game_typed_loops | 11.1 ms | 2.7 ms | 4.15× |
| game_utilities | 28.3 ms | 4.0 ms | 7.12× |
| game_callables | 9.2 ms | 4.5 ms | 2.04× |
| game_casts | 9.6 ms | 4.4 ms | 2.16× |
| game_coroutines | 14.4 ms | 2.9 ms | 4.93× |
| game_duplicate | 9.8 ms | 8.4 ms | 1.16× |
| game_lambdas | 14.1 ms | 7.5 ms | 1.87× |
| game_self_lambdas | 10.6 ms | 4.6 ms | 2.28× |
| game_variant_utilities | 20.4 ms | 2.6 ms | 7.71× |
| engine_variant_args | 14.7 ms | 9.5 ms | 1.55× |
| game_await | 9.4 ms | 8.2 ms | 1.14× |
| game_self_args | 10.6 ms | 2.7 ms | 3.95× |
| game_member_lines | 18.5 ms | 1.7 ms | 10.88× |
| game_untyped_values | 25.1 ms | 5.1 ms | 4.96× |
| game_setters | 15.4 ms | 2.4 ms | 6.36× |
| game_instances | 20.9 ms | 12.0 ms | 1.74× |
| game_script_values | 12.5 ms | 4.7 ms | 2.66× |
| engine_defaults | 12.4 ms | 9.6 ms | 1.29× |
| engine_heap_results | 52.5 ms | 30.3 ms | 1.73× |
| game_folded_constants | 109.4 ms | 2.7 ms | 40.61× |
| game_folded_divisors | 43.8 ms | 2.0 ms | 21.87× |
| game_packed_temporaries | 10.3 ms | 2.3 ms | 4.50× |
| game_typed_checks | 9.8 ms | 1.9 ms | 5.27× |
| game_scripted_props | 33.3 ms | 15.5 ms | 2.15× |
| game_sieve | 731.3 ms | 62.7 ms | 11.66× |
| game_sieve_untyped | 1131.2 ms | 385.7 ms | 2.93× |
| game_sieve_array | 913.2 ms | 50.2 ms | 18.19× |
| untyped_len | 44.9 ms | 14.2 ms | 3.17× |
| game_untyped_filter | 60.5 ms | 4.3 ms | 13.92× |
| game_untyped_counts | 35.5 ms | 1.3 ms | 26.96× |
| game_untyped_clamps | 35.0 ms | 0.7 ms | 49.50× |
| game_untyped_int_utilities | 18.5 ms | 2.1 ms | 8.71× |
| game_untyped_vectors | 20.2 ms | 3.8 ms | 5.37× |
| game_untyped_packed_loops | 51.3 ms | 35.1 ms | 1.46× |
| grit_sum_to | 100.2 ms | < 0.1 ms | > 1002× |
| grit_collatz_steps | 764.8 ms | 27.3 ms | 27.99× |
| grit_count_primes | 109.9 ms | 5.0 ms | 21.90× |
| grit_mandelbrot | 189.2 ms | 9.3 ms | 20.41× |
| grit_particles | 19.0 ms | 2.5 ms | 7.63× |
| grit_build_text | 12.0 ms | 9.7 ms | 1.24× |
| grit_count_keys | 48.1 ms | 13.0 ms | 3.70× |
| grit_spawn_nodes | 14.3 ms | 13.0 ms | 1.10× |
| grit_node_properties | 45.2 ms | 23.0 ms | 1.97× |
| grit_self_properties | 29.8 ms | 18.0 ms | 1.65× |
