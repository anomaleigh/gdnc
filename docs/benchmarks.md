# Benchmarks

How much faster a GDNC-compiled game runs than the same game interpreted,
measured on what players run: release exports (requirements.md §6.6).

## Latest: release exports

Written by `python3 tools/bench.py --write docs/benchmarks.md`.
Times are of later calls, once settled ([method](#method)).

**4.8× faster on average** (geometric mean of every benchmark but
grit_sum_to, which takes no measurable time compiled). By category (§6.6):

- **Typed maths** (typed_int, typed_float, typed_calls, vector_math,
  indexing, typed_builtin): 2.1–16× faster than the interpreter.
- **Untyped logic** (untyped_logic, dynamic_calls, untyped_containers):
  3.3–5.1× faster. In release builds a call by name on an object with a
  compiled script calls its method directly (dynamic_calls).
- **Signals into script methods** (signal_dispatch): 2.1× faster.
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
  names passed to and from the engine (game_ui, 1.64×) and Strings copied
  around (game_strings, 2.09×).
- **Dictionaries** (the `dict_*` benchmarks: String, StringName and typed
  keys, iteration): 2.6–3.0× faster. Reads with int, StringName and
  String keys find the entry in the engine's memory, and so do writes to
  a key that is already there; new keys are added by the engine. `get()`
  with a default that is a new Array or Dictionary (dict_get_default) is
  3.8× faster: the default is only built when the key is missing.
- **Common patterns** (engine methods returning objects, autoloads, a
  scripted scene instantiated, typed literals, typed loops, utility
  functions, a lambda called, casts, coroutines, a node duplicated):
  1.16–7.5× faster. The least gain is a scripted node duplicated
  (game_duplicate, 1.16×), mostly the engine's own copying, and typed
  literals built in a loop (game_typed_literals, 1.49×), mostly the
  engine building typed containers.
- **Patterns a second look at the compiled output found** (lambdas made
  and passed to filter() and others, lambdas reading their object's
  members, utility functions taking Variants, engine methods taking or
  returning Variants, an await resumed by a signal, `self` and a method
  used as values, members read over several lines, untyped values,
  members set directly and by name, objects made and dropped, a class held
  in a variable, engine methods given their defaults, Arrays and Dictionaries the engine
  returns): 1.13–11× faster.
  The least gain is a coroutine suspended and resumed by a signal
  (game_await, 1.13×), mostly the engine's signal and Callable work, and
  engine methods given their defaults (engine_defaults, 1.28×), mostly the
  engine's own work.
- **Constants Godot folds** (game_folded_constants, game_folded_divisors:
  math functions and `**` of constants): 22–41× faster. Their value can
  depend on the machine, so compiled code computes them once on the
  device, as the interpreter does when it loads the script.
- **A sieve of Eratosthenes** (primes up to 20,000,000 in packed arrays,
  as a user wrote one to compare GDNC with C++): typed (game_sieve)
  11.6× faster, untyped (game_sieve_untyped) 2.7× faster. Untyped, every
  operation checks the types of its values at run time, as GDScript's
  must; typed, the loops are plain machine arithmetic. game_sieve_array,
  the same count written as a textbook segmented sieve often is (marks in
  an `Array[bool]`, segments of √20,000,000, members for the primes and
  the count), is 16× faster, a little faster than game_sieve: a typed local
  array that never leaves its function is held as plain values, bools
  here, where GDScript keeps each mark as a whole Variant and checks every
  write to it (read-only, shared, of type bool).
- **Untyped code** (untyped locals as code often has them: an audio-style
  filter, loops over untyped counts indexing a packed array, game state
  kept in range with `clamp()`, `lerp()`, `max()` and `min()`, int and
  float utility functions given untyped values, movement with vector
  locals; `len()` of untyped values; untyped loops over packed
  arrays and a String): 1.43–50× faster (game_untyped_filter 14×,
  game_untyped_counts 27×, game_untyped_clamps 50×,
  game_untyped_int_utilities 8.5×, game_untyped_vectors 5.5×,
  untyped_len 3.1×). The least gain is untyped loops over packed
  arrays and a String (game_untyped_packed_loops, 1.43×): in loops over
  Strings and PackedStringArrays each element is still a String copied as
  the interpreter copies it.
  An untyped local whose every value has one type (an int, a float, a
  bool, a vector, a Color...) is compiled as if declared with that type,
  wherever GDScript's own rules give the same result.
- **Grit's benchmarks** (the `grit_*` benchmarks, ported unchanged from
  [Grit](https://github.com/DasDarki/grit) with its inputs): 1.09–29×
  faster; `grit_sum_to` is reduced to a formula by the C++ compiler. See
  [the history](benchmarks-history.md#grits-benchmarks-and-what-they-led-to-2026-11-30)
  for a comparison with Grit's published times.
- **Real projects** (`tools/real_projects_check.py`, release exports):
  battle-board's seeded computer-against-computer matches run 5.82× faster
  compiled (the board AI 5.79×, the fight AI 6.59×, the fight simulation
  7.15×).

Machine: Apple M4 (macOS). Godot 4.8.stable, measured 2026-12-16 20:25 GMT.

<!-- release results -->

| Benchmark | Interpreted | Compiled | Speed-up |
| --- | ---: | ---: | ---: |
| typed_int | 63.2 ms | 4.0 ms | 15.77× |
| typed_float | 41.5 ms | 4.9 ms | 8.51× |
| untyped_logic | 78.6 ms | 20.6 ms | 3.82× |
| vector_math | 17.6 ms | 8.3 ms | 2.11× |
| node_properties | 15.8 ms | 8.6 ms | 1.84× |
| engine_calls | 9.2 ms | 7.3 ms | 1.25× |
| typed_builtin | 9.0 ms | 2.6 ms | 3.43× |
| indexing | 30.4 ms | 1.9 ms | 16.01× |
| dynamic_calls | 14.2 ms | 2.8 ms | 5.11× |
| signal_dispatch | 35.0 ms | 16.4 ms | 2.14× |
| typed_calls | 44.4 ms | 2.7 ms | 16.35× |
| game_members | 8.7 ms | 0.5 ms | 16.31× |
| game_copies | 4.4 ms | 1.4 ms | 3.15× |
| game_typed_arrays | 20.4 ms | 0.5 ms | 44.33× |
| game_typed_paths | 7.0 ms | 1.6 ms | 4.28× |
| game_object_calls | 32.1 ms | 2.8 ms | 11.32× |
| game_conversions | 23.5 ms | 6.9 ms | 3.39× |
| game_loops | 25.0 ms | 5.9 ms | 4.23× |
| game_match | 56.2 ms | 2.3 ms | 24.90× |
| game_values | 22.4 ms | 5.1 ms | 4.40× |
| game_helpers | 130.3 ms | 12.8 ms | 10.19× |
| game_untyped_members | 27.0 ms | 9.2 ms | 2.94× |
| game_strings | 26.3 ms | 12.6 ms | 2.09× |
| game_grid | 19.4 ms | 0.4 ms | 51.57× |
| game_packed | 19.5 ms | 2.1 ms | 9.39× |
| game_names | 26.6 ms | 8.9 ms | 2.98× |
| game_vectors | 11.9 ms | 1.1 ms | 10.71× |
| game_shape_methods | 17.4 ms | 1.6 ms | 11.11× |
| game_ui | 9.9 ms | 6.1 ms | 1.64× |
| game_validity | 59.3 ms | 16.8 ms | 3.54× |
| game_object_compare | 31.9 ms | 8.9 ms | 3.60× |
| game_hierarchy | 36.9 ms | 7.5 ms | 4.91× |
| dict_string_keys | 13.6 ms | 4.5 ms | 3.03× |
| dict_name_keys | 7.3 ms | 2.5 ms | 2.89× |
| dict_typed | 12.6 ms | 4.4 ms | 2.87× |
| dict_iterate | 6.7 ms | 2.5 ms | 2.64× |
| dict_get_default | 46.0 ms | 12.1 ms | 3.80× |
| untyped_containers | 36.0 ms | 10.9 ms | 3.31× |
| script_engine_props | 18.5 ms | 8.4 ms | 2.21× |
| engine_object_calls | 10.8 ms | 4.6 ms | 2.33× |
| game_autoloads | 14.5 ms | 3.7 ms | 3.97× |
| game_spawn | 12.2 ms | 2.9 ms | 4.18× |
| game_typed_literals | 18.3 ms | 12.3 ms | 1.49× |
| game_typed_loops | 11.1 ms | 2.6 ms | 4.25× |
| game_utilities | 28.7 ms | 3.8 ms | 7.51× |
| game_callables | 9.4 ms | 4.2 ms | 2.21× |
| game_casts | 9.6 ms | 4.4 ms | 2.18× |
| game_coroutines | 13.7 ms | 2.9 ms | 4.70× |
| game_duplicate | 9.7 ms | 8.4 ms | 1.16× |
| game_lambdas | 14.1 ms | 7.5 ms | 1.87× |
| game_self_lambdas | 10.7 ms | 4.7 ms | 2.29× |
| game_variant_utilities | 20.4 ms | 2.6 ms | 7.72× |
| engine_variant_args | 14.7 ms | 9.3 ms | 1.59× |
| game_await | 9.3 ms | 8.2 ms | 1.13× |
| game_self_args | 10.6 ms | 2.7 ms | 3.96× |
| game_member_lines | 18.6 ms | 1.7 ms | 10.86× |
| game_untyped_values | 25.1 ms | 5.2 ms | 4.88× |
| game_setters | 15.4 ms | 2.4 ms | 6.33× |
| game_instances | 20.7 ms | 12.0 ms | 1.73× |
| game_script_values | 12.9 ms | 4.7 ms | 2.76× |
| engine_defaults | 12.3 ms | 9.6 ms | 1.28× |
| engine_heap_results | 51.8 ms | 30.3 ms | 1.71× |
| game_folded_constants | 109.4 ms | 2.7 ms | 40.54× |
| game_folded_divisors | 43.9 ms | 2.0 ms | 21.93× |
| game_packed_temporaries | 10.4 ms | 2.3 ms | 4.50× |
| game_typed_checks | 9.9 ms | 1.9 ms | 5.16× |
| game_scripted_props | 33.1 ms | 15.5 ms | 2.13× |
| game_sieve | 725.5 ms | 62.6 ms | 11.59× |
| game_sieve_untyped | 1131.7 ms | 410.8 ms | 2.75× |
| game_sieve_array | 909.2 ms | 55.3 ms | 16.45× |
| untyped_len | 44.4 ms | 14.1 ms | 3.15× |
| game_untyped_filter | 60.6 ms | 4.3 ms | 14.04× |
| game_untyped_counts | 35.3 ms | 1.3 ms | 27.37× |
| game_untyped_clamps | 35.0 ms | 0.7 ms | 49.77× |
| game_untyped_int_utilities | 18.3 ms | 2.2 ms | 8.25× |
| game_untyped_vectors | 20.2 ms | 3.7 ms | 5.48× |
| game_untyped_packed_loops | 51.3 ms | 35.8 ms | 1.43× |
| grit_sum_to | 102.9 ms | < 0.1 ms | > 1029× |
| grit_collatz_steps | 760.3 ms | 26.1 ms | 29.08× |
| grit_count_primes | 109.6 ms | 4.9 ms | 22.48× |
| grit_mandelbrot | 188.6 ms | 8.9 ms | 21.12× |
| grit_particles | 19.2 ms | 2.5 ms | 7.64× |
| grit_build_text | 12.0 ms | 9.9 ms | 1.22× |
| grit_count_keys | 48.5 ms | 12.8 ms | 3.80× |
| grit_spawn_nodes | 14.1 ms | 12.9 ms | 1.09× |
| grit_node_properties | 45.0 ms | 23.5 ms | 1.91× |
| grit_self_properties | 30.6 ms | 17.8 ms | 1.72× |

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

A browser starts each function in code it compiled quickly and moves to
optimised code while the game runs, so a first call can take longer than
later ones, interpreted and compiled alike. Release exports run long loops
in batches, so that optimised code takes over while a loop is running, not
only at the next call. The table gives both.

Over the benchmarks (geometric mean of all but grit_sum_to, which takes no
measurable time compiled), compiled code linked in is 5.0× faster on the
first call and 5.3× on later ones (5.1× and 5.3× with threads), and beside
the engine 4.3× and 4.5×. Linked in, on later calls, typed maths is 2.8–22×
faster, untyped logic 3.5–5.5×, signals into script methods 2.2× and
engine-heavy code 1.1–2.5×.

Other browsers, linked in, measured 2026-12-17 the same way (`--batches
--browser safari` and `firefox`), each against the interpreted game in the
same browser:

| Browser | First call, no threads | With threads | Later calls, no threads | With threads |
| --- | ---: | ---: | ---: | ---: |
| Safari 27.3 | 4.6× | 4.5× | 6.0× | 5.6× |
| Firefox 162 (Linux, in a container) | 3.9× | 4.0× | 4.3× | 4.3× |

Multipliers compare two builds on one platform: they do not compare the web
with macOS. A sieve in an `Array[bool]` (game_sieve_array) is 16× faster
compiled on both, and takes 80 ms on the web and 55 ms on macOS.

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
| typed_int | 270.6 ms | 7.1 ms | 38.25× | 107.5 ms | 6.8 ms | 15.79× | 6.8 ms | 15.78× |
| typed_float | 218.6 ms | 5.4 ms | 40.52× | 76.8 ms | 5.1 ms | 15.11× | 5.0 ms | 15.26× |
| untyped_logic | 129.7 ms | 38.3 ms | 3.38× | 131.4 ms | 38.2 ms | 3.45× | 35.1 ms | 3.75× |
| vector_math | 80.2 ms | 11.1 ms | 7.20× | 29.3 ms | 10.6 ms | 2.76× | 11.5 ms | 2.55× |
| node_properties | 57.0 ms | 14.3 ms | 3.99× | 27.0 ms | 10.9 ms | 2.49× | 20.5 ms | 1.32× |
| engine_calls | 37.0 ms | 15.6 ms | 2.37× | 15.9 ms | 14.4 ms | 1.10× | 21.1 ms | 0.75× |
| typed_builtin | 35.5 ms | 4.8 ms | 7.33× | 14.6 ms | 3.4 ms | 4.30× | 6.5 ms | 2.26× |
| indexing | 57.7 ms | 4.4 ms | 13.25× | 50.9 ms | 4.0 ms | 12.74× | 4.5 ms | 11.28× |
| dynamic_calls | 21.7 ms | 4.7 ms | 4.61× | 20.0 ms | 3.6 ms | 5.52× | 6.6 ms | 3.01× |
| signal_dispatch | 65.6 ms | 31.9 ms | 2.06× | 63.8 ms | 29.6 ms | 2.16× | 40.0 ms | 1.59× |
| typed_calls | 69.0 ms | 3.2 ms | 21.76× | 65.7 ms | 2.9 ms | 22.37× | 2.9 ms | 22.37× |
| game_members | 24.7 ms | 1.8 ms | 14.02× | 13.9 ms | 0.9 ms | 14.74× | 1.0 ms | 14.14× |
| game_copies | 7.5 ms | 4.1 ms | 1.82× | 5.9 ms | 1.8 ms | 3.24× | 2.6 ms | 2.29× |
| game_typed_arrays | 106.2 ms | 2.0 ms | 54.19× | 32.7 ms | 1.6 ms | 20.16× | 1.9 ms | 17.42× |
| game_typed_paths | 11.5 ms | 2.7 ms | 4.31× | 11.2 ms | 2.1 ms | 5.21× | 2.1 ms | 5.22× |
| game_object_calls | 54.3 ms | 5.8 ms | 9.41× | 51.9 ms | 5.0 ms | 10.45× | 5.0 ms | 10.44× |
| game_conversions | 47.0 ms | 7.4 ms | 6.37× | 48.9 ms | 7.1 ms | 6.86× | 7.1 ms | 6.90× |
| game_loops | 39.4 ms | 8.2 ms | 4.81× | 40.2 ms | 7.7 ms | 5.21× | 8.6 ms | 4.68× |
| game_match | 264.5 ms | 5.7 ms | 46.25× | 95.9 ms | 4.7 ms | 20.34× | 4.7 ms | 20.45× |
| game_values | 114.4 ms | 8.7 ms | 13.18× | 39.6 ms | 8.1 ms | 4.88× | 8.4 ms | 4.70× |
| game_helpers | 279.3 ms | 27.4 ms | 10.19× | 211.6 ms | 26.3 ms | 8.04× | 28.5 ms | 7.44× |
| game_untyped_members | 49.1 ms | 24.6 ms | 1.99× | 49.1 ms | 23.7 ms | 2.07× | 27.1 ms | 1.81× |
| game_strings | 47.2 ms | 20.7 ms | 2.28× | 47.0 ms | 20.8 ms | 2.26× | 20.6 ms | 2.28× |
| game_grid | 35.3 ms | 1.2 ms | 29.28× | 34.3 ms | 1.0 ms | 35.59× | 1.2 ms | 27.58× |
| game_packed | 38.1 ms | 4.3 ms | 8.92× | 38.2 ms | 3.6 ms | 10.49× | 4.4 ms | 8.72× |
| game_names | 44.7 ms | 19.1 ms | 2.34× | 44.1 ms | 18.9 ms | 2.34× | 20.5 ms | 2.15× |
| game_vectors | 22.6 ms | 2.1 ms | 10.75× | 21.8 ms | 1.3 ms | 16.29× | 1.2 ms | 17.61× |
| game_shape_methods | 26.5 ms | 3.1 ms | 8.65× | 26.2 ms | 2.5 ms | 10.44× | 2.7 ms | 9.55× |
| game_ui | 20.6 ms | 14.0 ms | 1.46× | 18.2 ms | 10.6 ms | 1.72× | 12.5 ms | 1.46× |
| game_validity | 97.9 ms | 27.0 ms | 3.63× | 95.1 ms | 24.6 ms | 3.86× | 34.6 ms | 2.75× |
| game_object_compare | 41.3 ms | 14.4 ms | 2.87× | 41.0 ms | 13.2 ms | 3.10× | 13.7 ms | 3.00× |
| game_hierarchy | 65.2 ms | 11.7 ms | 5.60× | 64.7 ms | 10.8 ms | 5.98× | 10.5 ms | 6.14× |
| dict_string_keys | 24.4 ms | 7.7 ms | 3.16× | 24.2 ms | 6.9 ms | 3.49× | 6.8 ms | 3.54× |
| dict_name_keys | 13.2 ms | 5.6 ms | 2.37× | 13.2 ms | 5.8 ms | 2.27× | 5.4 ms | 2.45× |
| dict_typed | 22.7 ms | 7.2 ms | 3.17× | 22.8 ms | 6.5 ms | 3.50× | 6.6 ms | 3.46× |
| dict_iterate | 11.2 ms | 6.2 ms | 1.80× | 10.9 ms | 5.1 ms | 2.15× | 5.2 ms | 2.09× |
| dict_get_default | 64.7 ms | 20.3 ms | 3.19× | 63.5 ms | 19.1 ms | 3.33× | 20.9 ms | 3.03× |
| untyped_containers | 69.2 ms | 19.0 ms | 3.64× | 68.8 ms | 17.9 ms | 3.84× | 20.1 ms | 3.42× |
| script_engine_props | 41.9 ms | 14.3 ms | 2.92× | 43.1 ms | 13.0 ms | 3.31× | 21.0 ms | 2.06× |
| engine_object_calls | 21.0 ms | 13.0 ms | 1.61× | 20.2 ms | 11.0 ms | 1.83× | 13.2 ms | 1.52× |
| game_autoloads | 25.2 ms | 5.3 ms | 4.77× | 25.1 ms | 4.4 ms | 5.65× | 5.0 ms | 5.00× |
| game_spawn | 19.3 ms | 6.4 ms | 3.00× | 18.4 ms | 4.3 ms | 4.29× | 5.0 ms | 3.69× |
| game_typed_literals | 26.2 ms | 18.8 ms | 1.40× | 25.7 ms | 17.2 ms | 1.49× | 22.7 ms | 1.13× |
| game_typed_loops | 15.7 ms | 5.7 ms | 2.74× | 15.4 ms | 4.5 ms | 3.46× | 6.4 ms | 2.42× |
| game_utilities | 46.8 ms | 3.9 ms | 12.05× | 44.8 ms | 3.8 ms | 11.85× | 3.8 ms | 11.83× |
| game_callables | 19.5 ms | 11.3 ms | 1.72× | 19.3 ms | 8.9 ms | 2.16× | 13.4 ms | 1.44× |
| game_casts | 16.5 ms | 8.0 ms | 2.05× | 16.4 ms | 6.4 ms | 2.56× | 8.4 ms | 1.96× |
| game_coroutines | 23.4 ms | 6.2 ms | 3.80× | 23.6 ms | 4.3 ms | 5.43× | 4.6 ms | 5.09× |
| game_duplicate | 19.2 ms | 18.8 ms | 1.03× | 15.4 ms | 14.1 ms | 1.09× | 16.1 ms | 0.96× |
| game_lambdas | 24.3 ms | 16.7 ms | 1.45× | 23.2 ms | 13.3 ms | 1.74× | 17.8 ms | 1.30× |
| game_self_lambdas | 23.7 ms | 11.0 ms | 2.15× | 23.2 ms | 9.7 ms | 2.39× | 16.6 ms | 1.40× |
| game_variant_utilities | 46.5 ms | 4.5 ms | 10.22× | 44.7 ms | 3.6 ms | 12.34× | 3.6 ms | 12.44× |
| engine_variant_args | 30.1 ms | 20.2 ms | 1.49× | 28.4 ms | 18.4 ms | 1.55× | 23.6 ms | 1.20× |
| game_await | 13.7 ms | 17.1 ms | 0.80× | 12.0 ms | 11.8 ms | 1.02× | 15.2 ms | 0.79× |
| game_self_args | 18.6 ms | 7.7 ms | 2.41× | 17.6 ms | 6.5 ms | 2.69× | 9.1 ms | 1.94× |
| game_member_lines | 29.1 ms | 5.0 ms | 5.78× | 28.6 ms | 2.7 ms | 10.64× | 3.0 ms | 9.57× |
| game_untyped_values | 45.4 ms | 9.7 ms | 4.68× | 44.2 ms | 8.4 ms | 5.28× | 11.2 ms | 3.95× |
| game_setters | 27.4 ms | 6.4 ms | 4.30× | 27.2 ms | 4.6 ms | 5.90× | 5.7 ms | 4.81× |
| game_instances | 28.4 ms | 16.2 ms | 1.76× | 27.2 ms | 14.3 ms | 1.91× | 20.5 ms | 1.33× |
| game_script_values | 17.9 ms | 9.1 ms | 1.96× | 17.9 ms | 7.0 ms | 2.55× | 10.4 ms | 1.72× |
| engine_defaults | 18.2 ms | 12.9 ms | 1.41× | 16.2 ms | 11.0 ms | 1.48× | 12.0 ms | 1.35× |
| engine_heap_results | 93.5 ms | 57.6 ms | 1.62× | 85.3 ms | 50.7 ms | 1.68× | 62.1 ms | 1.37× |
| game_folded_constants | 226.1 ms | 4.8 ms | 47.55× | 227.8 ms | 3.7 ms | 61.83× | 3.0 ms | 76.45× |
| game_folded_divisors | 81.4 ms | 2.3 ms | 35.37× | 80.2 ms | 2.0 ms | 39.62× | 2.0 ms | 39.62× |
| game_packed_temporaries | 17.8 ms | 4.3 ms | 4.12× | 17.6 ms | 3.1 ms | 5.64× | 4.0 ms | 4.35× |
| game_typed_checks | 17.0 ms | 3.5 ms | 4.85× | 16.8 ms | 2.7 ms | 6.21× | 3.9 ms | 4.33× |
| game_scripted_props | 81.7 ms | 28.6 ms | 2.86× | 80.4 ms | 28.5 ms | 2.82× | 38.8 ms | 2.07× |
| game_sieve | 1357.7 ms | 114.7 ms | 11.84× | 1356.9 ms | 114.0 ms | 11.90× | 123.3 ms | 11.00× |
| game_sieve_untyped | 1857.7 ms | 673.1 ms | 2.76× | 1847.8 ms | 653.4 ms | 2.83× | 671.2 ms | 2.75× |
| game_sieve_array | 1315.0 ms | 81.0 ms | 16.22× | 1319.2 ms | 79.7 ms | 16.54× | 71.2 ms | 18.52× |
| untyped_len | 67.7 ms | 23.2 ms | 2.92× | 67.5 ms | 19.4 ms | 3.48× | 19.8 ms | 3.41× |
| game_untyped_filter | 98.5 ms | 14.7 ms | 6.71× | 99.0 ms | 7.1 ms | 14.02× | 9.7 ms | 10.25× |
| game_untyped_counts | 62.1 ms | 2.8 ms | 22.49× | 62.5 ms | 2.3 ms | 26.88× | 2.8 ms | 22.28× |
| game_untyped_clamps | 77.3 ms | 1.3 ms | 61.36× | 75.7 ms | 0.8 ms | 100.97× | 0.8 ms | 100.30× |
| game_untyped_int_utilities | 33.5 ms | 4.1 ms | 8.11× | 33.0 ms | 3.0 ms | 11.12× | 4.1 ms | 8.04× |
| game_untyped_vectors | 44.1 ms | 5.4 ms | 8.21× | 42.9 ms | 5.2 ms | 8.28× | 5.2 ms | 8.27× |
| game_untyped_packed_loops | 77.6 ms | 57.1 ms | 1.36× | 77.0 ms | 49.0 ms | 1.57× | 51.8 ms | 1.49× |
| grit_sum_to | 169.2 ms | < 0.1 ms | > 1692× | 169.3 ms | < 0.1 ms | > 1693× | < 0.1 ms | > 1693× |
| grit_collatz_steps | 1298.9 ms | 35.4 ms | 36.71× | 1303.2 ms | 35.3 ms | 36.96× | 35.3 ms | 36.94× |
| grit_count_primes | 203.1 ms | 4.7 ms | 43.36× | 202.2 ms | 4.6 ms | 44.25× | 4.6 ms | 44.11× |
| grit_mandelbrot | 363.8 ms | 10.2 ms | 35.56× | 365.7 ms | 9.5 ms | 38.48× | 9.5 ms | 38.64× |
| grit_particles | 37.5 ms | 5.6 ms | 6.66× | 36.3 ms | 4.3 ms | 8.36× | 5.1 ms | 7.13× |
| grit_build_text | 19.4 ms | 14.8 ms | 1.31× | 16.7 ms | 11.3 ms | 1.48× | 13.6 ms | 1.23× |
| grit_count_keys | 84.9 ms | 21.8 ms | 3.90× | 85.2 ms | 21.3 ms | 3.99× | 22.2 ms | 3.83× |
| grit_spawn_nodes | 20.6 ms | 20.0 ms | 1.03× | 18.4 ms | 17.0 ms | 1.08× | 21.9 ms | 0.84× |
| grit_node_properties | 81.1 ms | 45.3 ms | 1.79× | 84.9 ms | 44.3 ms | 1.92× | 55.0 ms | 1.54× |
| grit_self_properties | 78.9 ms | 38.4 ms | 2.05× | 80.6 ms | 36.7 ms | 2.20× | 55.0 ms | 1.47× |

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

- **Long loops in web release exports run in batches**, so a browser's
  optimised code takes over during a first call: 1.28× faster on first
  calls over the benchmarks, game_sieve_array 142 to 71 ms. The batches
  cost later calls 0.7 % on average, and 6 to 18 % on a dozen loops over
  untyped values and engine objects; several forms were measured and this
  one costs least. Loops over containers are left whole, and
  battle-board's matches take the same time.

In that run game_callables (4.1 to 4.4 ms) and game_setters (2.3 to 2.4 ms)
moved the other way on identical machine code, which now sits at other
addresses. Every desktop benchmark stays faster compiled than interpreted.
