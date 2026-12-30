# Benchmarks

How much faster a GDNC-compiled game runs than the same game interpreted,
measured on what players run: release exports (requirements.md §6.6).

## Latest: release exports

Written by `python3 tools/bench.py --write docs/benchmarks.md`.
Times are of later calls, once settled ([method](#method)).

**6.4× faster on average** (geometric mean of every benchmark but
grit_sum_to, which takes no measurable time compiled). By category (§6.6):

- **Typed maths** (typed_int, typed_float, typed_calls, vector_math,
  indexing, typed_builtin): 2.1–16× faster than the interpreter.
- **Untyped logic** (untyped_logic, dynamic_calls, untyped_containers):
  3.2–7.3× faster. In release builds a call by name on an object with a
  compiled script calls its method directly (dynamic_calls).
- **Signals into script methods** (signal_dispatch): 2.1× faster.
- **Engine-heavy code** (node_properties, engine_calls): 1.4–2.2× faster.
  Engine properties are read and written through their getters and
  setters directly where that is exactly what the lookup by name would do
  (no `_get`/`_set` on the object's script), and release builds call
  engine methods without re-validating the object, as the interpreter's
  release build does. Most of the remaining time is in the engine itself.
  Engine properties of an object whose own script is compiled
  (script_engine_props) are 2.4× faster, with the object in an untyped
  local that only ever holds one type; reached through a variable of their
  engine class (game_scripted_props), 2.6×.
- **Game-shaped code** (the `game_*` benchmarks: script-typed members and
  calls, copies, typed arrays, conversions, loops, `match`, values built
  from components, helper functions, members by name, Strings, grid
  maths, packed arrays, names compared, constant text passed to
  functions, 3D maths, user-interface text,
  objects checked for validity, methods through a class hierarchy,
  rectangles, directions and bases changed by their own methods, a
  packed array kept from a function's result, a typed Array of a script
  class taken from an untyped value): 1.7–54× faster. The least gain is
  where most of the time is the engine's own work: user-interface text and
  names passed to and from the engine (game_ui, 1.72×) and Strings copied
  around (game_strings, 2.21×).
- **Calls between scripts** (cross_script_calls: small integer functions
  of another script; mixed_overrides: overridden methods; member_leaf:
  members read around a call to a small helper; packed_argument: a packed
  array passed to a function that only reads it; coroutine_buffer: arrays
  held across an `await`): 4.0–58× faster (cross_script_calls 16×,
  mixed_overrides 12×, member_leaf 58×, packed_argument 37×,
  coroutine_buffer 4.0×).
- **Dictionaries** (the `dict_*` benchmarks: String, StringName and typed
  keys, iteration): 2.6–3.6× faster. Reads with int, StringName and
  String keys find the entry in the engine's memory, and so do writes to
  a key that is already there; new keys are added by the engine. `get()`
  with a default that is a new Array or Dictionary (dict_get_default) is
  3.7× faster: the default is only built when the key is missing.
- **Common patterns** (engine methods returning objects, autoloads, a
  scripted scene instantiated, typed literals, typed loops, utility
  functions, a lambda called, casts, coroutines, a node duplicated):
  1.19–10× faster. The least gain is a scripted node duplicated
  (game_duplicate, 1.19×), mostly the engine's own copying.
- **Patterns a second look at the compiled output found** (lambdas made
  and passed to filter() and others, lambdas reading their object's
  members, utility functions taking Variants, engine methods taking or
  returning Variants, an await resumed by a signal, `self` and a method
  used as values, members read over several lines, untyped values,
  members set directly and by name, objects made and dropped, a class held
  in a variable, engine methods given their defaults, Arrays and Dictionaries the engine
  returns): 1.22–11× faster.
  The least gain is a coroutine suspended and resumed by a signal
  (game_await, 1.22×), mostly the engine's signal and Callable work, and
  engine methods given their defaults (engine_defaults, 1.30×), mostly the
  engine's own work.
- **Constants Godot folds** (game_folded_constants, game_folded_divisors:
  math functions and `**` of constants): 22–40× faster. Their value can
  depend on the machine, so compiled code computes them once on the
  device, as the interpreter does when it loads the script.
- **A sieve of Eratosthenes** (primes up to 20,000,000 in packed arrays,
  as a user wrote one to compare GDNC with C++): typed (game_sieve)
  48× faster, untyped (game_sieve_untyped) 76× faster. Typed, the loops
  are plain machine arithmetic, and a packed array only its function holds
  is read and written in place for the whole loop. Untyped, every
  operation checks the types of its values at run time, as GDScript's
  must, but the type of a packed array is checked once per loop, and an
  untyped array filled only with ints is looped over as ints.
  game_sieve_array, the same count written as a textbook segmented sieve
  often is (marks in an `Array[bool]`, segments of √20,000,000, members
  for the primes and the count), is 20× faster: a typed local array that
  never leaves its function is held as plain values, bools here, where
  GDScript keeps each mark as a whole Variant and checks every write to
  it (read-only, shared, of type bool), and its loops check their range
  against the array once, not at every mark.
- **Untyped code** (untyped locals as code often has them: an audio-style
  filter, loops over untyped counts indexing a packed array, game state
  kept in range with `clamp()`, `lerp()`, `max()` and `min()`, int and
  float utility functions given untyped values, movement with vector
  locals; `len()` of untyped values; untyped loops over packed
  arrays and a String; a local holding an int or a float on every path
  through an `if`): 3.0–250× faster (game_untyped_filter 14×,
  game_untyped_counts 250×, game_untyped_clamps 49×,
  game_untyped_int_utilities 8.4×, game_untyped_vectors 6.3×,
  untyped_len 3.0×, game_untyped_packed_loops 6.0×,
  game_local_branches 11×). In loops over Strings and PackedStringArrays
  each element is still a String copied as the interpreter copies it.
  An untyped local whose every value has one type (an int, a float, a
  bool, a vector, a Color...) is compiled as if declared with that type,
  wherever GDScript's own rules give the same result.
- **Grit's benchmarks** (the `grit_*` benchmarks, ported unchanged from
  [Grit](https://github.com/DasDarki/grit) with its inputs): 1.54–66×
  faster; `grit_sum_to` is reduced to a formula by the C++ compiler. See
  [the history](benchmarks-history.md#grits-benchmarks-and-what-they-led-to-2026-11-30)
  for a comparison with Grit's published times.
- **Real projects** (`tools/real_projects_check.py`, release exports):
  battle-board's seeded computer-against-computer matches run 5.82× faster
  compiled (the board AI 5.79×, the fight AI 6.55×, the fight simulation
  7.18×).

Machine: Apple M4 (macOS). Godot 4.8.stable, measured 2026-12-20 20:16 GMT.

<!-- release results -->

| Benchmark | Interpreted | Compiled | Speed-up |
| --- | ---: | ---: | ---: |
| typed_int | 63.9 ms | 4.1 ms | 15.75× |
| typed_float | 41.9 ms | 5.1 ms | 8.28× |
| untyped_logic | 79.2 ms | 20.8 ms | 3.81× |
| vector_math | 17.6 ms | 8.4 ms | 2.10× |
| node_properties | 15.8 ms | 7.4 ms | 2.15× |
| engine_calls | 9.2 ms | 6.6 ms | 1.39× |
| typed_builtin | 8.9 ms | 2.6 ms | 3.36× |
| indexing | 30.9 ms | 1.9 ms | 16.37× |
| dynamic_calls | 14.4 ms | 2.0 ms | 7.27× |
| signal_dispatch | 35.0 ms | 16.4 ms | 2.13× |
| typed_calls | 44.3 ms | 2.7 ms | 16.16× |
| cross_script_calls | 42.9 ms | 2.7 ms | 15.65× |
| mixed_overrides | 32.9 ms | 2.8 ms | 11.81× |
| member_leaf | 36.4 ms | 0.6 ms | 58.01× |
| packed_argument | 23.1 ms | 0.6 ms | 37.15× |
| coroutine_buffer | 14.9 ms | 3.7 ms | 4.00× |
| game_members | 8.6 ms | 0.5 ms | 16.05× |
| game_copies | 4.4 ms | 1.4 ms | 3.18× |
| game_typed_arrays | 20.4 ms | 0.4 ms | 54.41× |
| game_typed_paths | 7.2 ms | 1.6 ms | 4.44× |
| game_object_calls | 31.9 ms | 2.7 ms | 11.66× |
| game_conversions | 23.6 ms | 7.4 ms | 3.21× |
| game_loops | 25.1 ms | 6.1 ms | 4.14× |
| game_match | 55.5 ms | 2.0 ms | 28.34× |
| game_values | 22.4 ms | 5.1 ms | 4.41× |
| game_helpers | 130.9 ms | 13.0 ms | 10.05× |
| game_untyped_members | 27.1 ms | 5.5 ms | 4.90× |
| game_strings | 26.1 ms | 11.8 ms | 2.21× |
| game_grid | 19.6 ms | 0.4 ms | 51.97× |
| game_packed | 20.3 ms | 0.6 ms | 34.85× |
| game_names | 26.7 ms | 8.4 ms | 3.17× |
| game_text_arguments | 45.0 ms | 5.7 ms | 7.91× |
| game_vectors | 11.9 ms | 1.1 ms | 10.80× |
| game_shape_methods | 17.4 ms | 1.3 ms | 13.15× |
| game_ui | 9.8 ms | 5.7 ms | 1.72× |
| game_validity | 59.2 ms | 16.4 ms | 3.61× |
| game_object_compare | 31.9 ms | 8.8 ms | 3.63× |
| game_hierarchy | 36.9 ms | 7.7 ms | 4.79× |
| dict_string_keys | 13.6 ms | 3.8 ms | 3.61× |
| dict_name_keys | 7.4 ms | 2.1 ms | 3.43× |
| dict_typed | 12.7 ms | 3.5 ms | 3.58× |
| dict_iterate | 6.7 ms | 2.6 ms | 2.61× |
| dict_get_default | 46.3 ms | 12.5 ms | 3.70× |
| untyped_containers | 35.8 ms | 11.0 ms | 3.25× |
| script_engine_props | 18.5 ms | 7.6 ms | 2.43× |
| engine_object_calls | 10.8 ms | 4.1 ms | 2.66× |
| game_autoloads | 14.3 ms | 3.7 ms | 3.91× |
| game_spawn | 12.8 ms | 2.9 ms | 4.38× |
| game_typed_literals | 18.3 ms | 6.8 ms | 2.69× |
| game_typed_loops | 11.0 ms | 1.1 ms | 10.07× |
| game_utilities | 28.7 ms | 4.0 ms | 7.17× |
| game_callables | 9.4 ms | 4.1 ms | 2.31× |
| game_casts | 9.6 ms | 2.1 ms | 4.61× |
| game_coroutines | 14.3 ms | 2.9 ms | 4.92× |
| game_duplicate | 9.9 ms | 8.3 ms | 1.19× |
| game_lambdas | 14.1 ms | 7.3 ms | 1.93× |
| game_self_lambdas | 10.7 ms | 4.5 ms | 2.36× |
| game_variant_utilities | 20.4 ms | 2.7 ms | 7.70× |
| engine_variant_args | 14.7 ms | 9.2 ms | 1.60× |
| game_await | 9.3 ms | 7.7 ms | 1.22× |
| game_self_args | 10.7 ms | 2.6 ms | 4.09× |
| game_member_lines | 18.5 ms | 1.7 ms | 10.70× |
| game_untyped_values | 25.1 ms | 4.6 ms | 5.41× |
| game_setters | 15.4 ms | 2.3 ms | 6.86× |
| game_instances | 20.7 ms | 11.9 ms | 1.75× |
| game_script_values | 12.9 ms | 4.7 ms | 2.74× |
| engine_defaults | 12.4 ms | 9.5 ms | 1.30× |
| engine_heap_results | 52.7 ms | 26.7 ms | 1.97× |
| game_folded_constants | 108.9 ms | 2.7 ms | 40.27× |
| game_folded_divisors | 43.8 ms | 2.0 ms | 21.89× |
| game_packed_temporaries | 10.5 ms | 2.3 ms | 4.50× |
| game_typed_checks | 9.9 ms | 1.9 ms | 5.32× |
| game_scripted_props | 33.3 ms | 12.9 ms | 2.59× |
| game_sieve | 729.2 ms | 15.2 ms | 47.94× |
| game_sieve_untyped | 1128.1 ms | 14.8 ms | 76.37× |
| game_sieve_array | 912.4 ms | 45.7 ms | 19.95× |
| untyped_len | 45.3 ms | 15.1 ms | 3.00× |
| game_untyped_filter | 61.0 ms | 4.4 ms | 14.00× |
| game_untyped_counts | 35.4 ms | 0.1 ms | 252.75× |
| game_local_branches | 7.4 ms | 0.7 ms | 10.84× |
| game_untyped_clamps | 34.9 ms | 0.7 ms | 49.37× |
| game_untyped_int_utilities | 18.5 ms | 2.2 ms | 8.44× |
| game_untyped_vectors | 20.4 ms | 3.2 ms | 6.27× |
| game_untyped_packed_loops | 51.7 ms | 8.7 ms | 5.96× |
| grit_sum_to | 101.5 ms | < 0.1 ms | > 1015× |
| grit_collatz_steps | 756.5 ms | 17.0 ms | 44.55× |
| grit_count_primes | 109.7 ms | 5.0 ms | 21.94× |
| grit_mandelbrot | 188.1 ms | 2.9 ms | 65.82× |
| grit_particles | 18.9 ms | 2.5 ms | 7.55× |
| grit_build_text | 11.8 ms | 4.4 ms | 2.71× |
| grit_count_keys | 48.1 ms | 9.7 ms | 4.94× |
| grit_spawn_nodes | 14.4 ms | 9.3 ms | 1.54× |
| grit_node_properties | 44.9 ms | 20.7 ms | 2.17× |
| grit_self_properties | 29.7 ms | 16.2 ms | 1.83× |

What to expect from a real game (§6.6): typed code doing heavy computation
gains most; untyped logic runs about 3 to 7 times faster; code that mostly
calls the engine 1.4 to 2.2 times, as most of its time is spent there. `gdnc report` lists the untyped places that
gain least, with how to type them.

One fix since rc6.8 costs time on purpose. A temporary holding a packed
array or another container is now cleared at the end of each statement, as
Godot clears it, so that a failed read in a release build gives null and
not an earlier line's container. A loop can then no longer reuse that
temporary's storage from one pass to the next, which costs about 9 % in
engine_heap_results (`var points := node.points`) and game_strings (packed
arrays read from an Array), at every code placement measured; both stay
about 1.8 and 1.9 times as fast as interpreted, and the median of all the
benchmarks did not move. Leaving out the clears that seem not to matter was
turned down: that reasoning is how the bug came about.

Compiled code must never be slower than the interpreter: `bench.py`
fails if any benchmark's compiled median is above its interpreted one.
Web exports are measured on their own ([below](#web-exports)).

Release builds have no symbols or debugger hooks, unless the project
turns on Always Track Call Stacks
([debugging.md](debugging.md#call-stacks-in-release-builds)). Debug builds (Export With
Debug, Run Compiled) are slower than these numbers: they keep a frame per
call for Godot's debugger.

## Web exports

Benchmarks measured 2026-12-20 on Godot 4.8 stable, in headless Chrome 159
on an M4 Mac, with `python3 tools/web_bench.py`; every result matched the
interpreted game's. Safari and Firefox were measured the same day; battle-board's matches and
download sizes on 2026-12-17.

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
measurable time compiled), compiled code linked in is 6.2× faster on the
first call and 6.8× on later ones (6.1× and 6.6× with threads), and beside
the engine 5.3× and 5.9×. Linked in, on later calls, typed maths is 2.8–22×
faster, untyped logic 3.3–13×, signals into script methods 2.1× and
engine-heavy code 1.4–2.5×. Loops the release compiler vectorises are not
run in batches on the web: unbatched they were faster on the first call too
([UPGRADING.md](UPGRADING.md#long-loops-on-the-web)).

Other browsers, linked in, measured 2026-12-20 the same way (`--browser
safari` and `firefox`), each against the interpreted game in the same
browser:

| Browser | First call, no threads | With threads | Later calls, no threads | With threads |
| --- | ---: | ---: | ---: | ---: |
| Safari 27.3 | 5.7× | 5.5× | 7.7× | 7.5× |
| Firefox 162 (Linux, in a container) | 4.8× | 4.9× | 5.5× | 5.4× |

Multipliers compare two builds on one platform: they do not compare the web
with macOS. A sieve in an `Array[bool]` (game_sieve_array) takes about 50 ms
compiled on both, 28× faster than interpreted on the web and 18× on macOS.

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
| typed_int | 267.2 ms | 7.1 ms | 37.61× | 106.2 ms | 6.8 ms | 15.59× | 6.8 ms | 15.58× |
| typed_float | 220.3 ms | 5.7 ms | 38.74× | 75.7 ms | 5.3 ms | 14.17× | 5.2 ms | 14.51× |
| untyped_logic | 133.8 ms | 38.5 ms | 3.48× | 135.1 ms | 38.1 ms | 3.54× | 35.2 ms | 3.83× |
| vector_math | 79.2 ms | 11.3 ms | 7.00× | 29.7 ms | 10.6 ms | 2.79× | 11.5 ms | 2.59× |
| node_properties | 57.0 ms | 14.2 ms | 4.00× | 27.0 ms | 10.8 ms | 2.51× | 20.9 ms | 1.29× |
| engine_calls | 20.2 ms | 14.8 ms | 1.36× | 19.2 ms | 13.6 ms | 1.40× | 20.6 ms | 0.93× |
| typed_builtin | 35.6 ms | 4.9 ms | 7.29× | 14.1 ms | 3.4 ms | 4.15× | 6.5 ms | 2.18× |
| indexing | 144.6 ms | 4.6 ms | 31.57× | 50.6 ms | 4.2 ms | 11.95× | 4.5 ms | 11.20× |
| dynamic_calls | 23.1 ms | 2.1 ms | 11.23× | 20.9 ms | 1.6 ms | 13.37× | 2.2 ms | 9.71× |
| signal_dispatch | 64.9 ms | 32.8 ms | 1.98× | 63.7 ms | 30.3 ms | 2.10× | 40.1 ms | 1.59× |
| typed_calls | 69.8 ms | 3.2 ms | 21.74× | 65.0 ms | 2.9 ms | 22.10× | 2.9 ms | 22.10× |
| cross_script_calls | 60.9 ms | 3.0 ms | 20.58× | 57.7 ms | 2.9 ms | 19.62× | 2.9 ms | 19.62× |
| mixed_overrides | 59.6 ms | 5.2 ms | 11.55× | 60.4 ms | 4.2 ms | 14.40× | 4.9 ms | 12.25× |
| member_leaf | 64.6 ms | 1.3 ms | 48.92× | 60.7 ms | 1.0 ms | 61.60× | 1.1 ms | 55.41× |
| packed_argument | 49.3 ms | 1.3 ms | 37.32× | 35.5 ms | 0.9 ms | 37.92× | 1.2 ms | 30.56× |
| coroutine_buffer | 24.0 ms | 9.1 ms | 2.65× | 21.9 ms | 7.3 ms | 2.99× | 7.8 ms | 2.82× |
| game_members | 23.4 ms | 1.5 ms | 15.67× | 13.9 ms | 0.9 ms | 14.89× | 1.0 ms | 14.14× |
| game_copies | 7.5 ms | 4.1 ms | 1.84× | 6.2 ms | 1.9 ms | 3.24× | 2.6 ms | 2.33× |
| game_typed_arrays | 106.4 ms | 1.0 ms | 104.33× | 34.0 ms | 0.8 ms | 44.80× | 0.8 ms | 45.40× |
| game_typed_paths | 11.6 ms | 2.7 ms | 4.30× | 11.9 ms | 2.1 ms | 5.58× | 2.1 ms | 5.55× |
| game_object_calls | 54.8 ms | 5.7 ms | 9.63× | 53.9 ms | 4.9 ms | 10.97× | 5.0 ms | 10.83× |
| game_conversions | 49.2 ms | 7.4 ms | 6.67× | 46.2 ms | 7.1 ms | 6.49× | 7.1 ms | 6.49× |
| game_loops | 39.3 ms | 8.6 ms | 4.58× | 39.6 ms | 8.0 ms | 4.95× | 8.7 ms | 4.55× |
| game_match | 109.1 ms | 5.2 ms | 20.89× | 105.2 ms | 4.2 ms | 24.76× | 4.4 ms | 23.78× |
| game_values | 114.5 ms | 9.0 ms | 12.68× | 39.8 ms | 8.2 ms | 4.85× | 8.3 ms | 4.80× |
| game_helpers | 216.0 ms | 25.2 ms | 8.56× | 214.2 ms | 24.2 ms | 8.85× | 29.0 ms | 7.38× |
| game_untyped_members | 50.2 ms | 10.9 ms | 4.62× | 50.4 ms | 8.6 ms | 5.86× | 11.7 ms | 4.30× |
| game_strings | 47.7 ms | 20.6 ms | 2.32× | 48.8 ms | 19.8 ms | 2.47× | 20.7 ms | 2.36× |
| game_grid | 36.3 ms | 1.2 ms | 30.28× | 34.4 ms | 1.0 ms | 35.79× | 1.2 ms | 28.04× |
| game_packed | 134.7 ms | 1.1 ms | 127.04× | 38.0 ms | 0.7 ms | 55.52× | 0.7 ms | 55.12× |
| game_names | 46.5 ms | 18.4 ms | 2.52× | 45.6 ms | 17.4 ms | 2.63× | 19.3 ms | 2.36× |
| game_text_arguments | 74.5 ms | 9.1 ms | 8.16× | 75.5 ms | 8.7 ms | 8.72× | 9.8 ms | 7.74× |
| game_vectors | 23.3 ms | 2.1 ms | 11.15× | 22.5 ms | 1.3 ms | 16.73× | 1.2 ms | 18.08× |
| game_shape_methods | 26.1 ms | 2.9 ms | 8.88× | 25.5 ms | 2.3 ms | 10.89× | 2.4 ms | 10.64× |
| game_ui | 20.7 ms | 13.6 ms | 1.52× | 18.5 ms | 10.3 ms | 1.80× | 12.4 ms | 1.49× |
| game_validity | 100.1 ms | 28.4 ms | 3.53× | 98.6 ms | 24.7 ms | 3.99× | 35.1 ms | 2.80× |
| game_object_compare | 43.5 ms | 14.2 ms | 3.06× | 43.4 ms | 13.0 ms | 3.34× | 13.6 ms | 3.19× |
| game_hierarchy | 65.7 ms | 11.8 ms | 5.58× | 65.3 ms | 10.6 ms | 6.19× | 10.5 ms | 6.22× |
| dict_string_keys | 25.5 ms | 8.3 ms | 3.08× | 25.0 ms | 7.1 ms | 3.51× | 6.9 ms | 3.64× |
| dict_name_keys | 13.7 ms | 5.5 ms | 2.50× | 13.8 ms | 4.8 ms | 2.85× | 5.1 ms | 2.69× |
| dict_typed | 24.4 ms | 7.3 ms | 3.34× | 24.5 ms | 6.3 ms | 3.87× | 6.6 ms | 3.69× |
| dict_iterate | 11.3 ms | 6.3 ms | 1.80× | 11.1 ms | 5.3 ms | 2.11× | 5.2 ms | 2.14× |
| dict_get_default | 64.1 ms | 20.2 ms | 3.17× | 64.2 ms | 19.7 ms | 3.25× | 20.8 ms | 3.09× |
| untyped_containers | 67.5 ms | 21.7 ms | 3.11× | 67.7 ms | 20.3 ms | 3.33× | 23.2 ms | 2.92× |
| script_engine_props | 39.6 ms | 13.9 ms | 2.85× | 42.3 ms | 12.7 ms | 3.33× | 20.7 ms | 2.04× |
| engine_object_calls | 20.9 ms | 11.0 ms | 1.89× | 20.1 ms | 8.9 ms | 2.26× | 12.8 ms | 1.57× |
| game_autoloads | 24.7 ms | 5.6 ms | 4.42× | 25.0 ms | 4.4 ms | 5.64× | 5.0 ms | 5.01× |
| game_spawn | 19.8 ms | 6.5 ms | 3.06× | 19.0 ms | 4.3 ms | 4.40× | 5.0 ms | 3.79× |
| game_typed_literals | 27.1 ms | 11.2 ms | 2.41× | 26.9 ms | 9.2 ms | 2.92× | 12.5 ms | 2.16× |
| game_typed_loops | 15.9 ms | 3.4 ms | 4.73× | 15.6 ms | 2.0 ms | 7.94× | 2.0 ms | 7.63× |
| game_utilities | 50.2 ms | 3.9 ms | 12.74× | 48.9 ms | 3.8 ms | 12.95× | 3.8 ms | 12.91× |
| game_callables | 19.1 ms | 11.6 ms | 1.65× | 18.8 ms | 9.0 ms | 2.08× | 13.0 ms | 1.45× |
| game_casts | 18.1 ms | 4.7 ms | 3.85× | 17.8 ms | 3.5 ms | 5.12× | 4.1 ms | 4.32× |
| game_coroutines | 22.8 ms | 6.3 ms | 3.62× | 22.3 ms | 4.5 ms | 4.96× | 4.7 ms | 4.79× |
| game_duplicate | 19.4 ms | 18.7 ms | 1.04× | 15.6 ms | 13.8 ms | 1.13× | 16.1 ms | 0.97× |
| game_lambdas | 24.5 ms | 16.0 ms | 1.53× | 23.4 ms | 13.8 ms | 1.70× | 17.3 ms | 1.35× |
| game_self_lambdas | 21.5 ms | 11.2 ms | 1.93× | 21.4 ms | 9.6 ms | 2.22× | 16.6 ms | 1.29× |
| game_variant_utilities | 56.2 ms | 4.2 ms | 13.44× | 55.0 ms | 3.2 ms | 17.39× | 3.3 ms | 16.55× |
| engine_variant_args | 29.5 ms | 20.0 ms | 1.48× | 28.5 ms | 17.4 ms | 1.63× | 23.9 ms | 1.19× |
| game_await | 13.5 ms | 16.8 ms | 0.80× | 12.0 ms | 11.9 ms | 1.01× | 15.2 ms | 0.79× |
| game_self_args | 18.6 ms | 8.1 ms | 2.28× | 18.0 ms | 6.5 ms | 2.76× | 8.6 ms | 2.11× |
| game_member_lines | 29.1 ms | 5.0 ms | 5.82× | 28.8 ms | 2.7 ms | 10.60× | 3.0 ms | 9.68× |
| game_untyped_values | 45.2 ms | 9.6 ms | 4.70× | 44.7 ms | 8.3 ms | 5.41× | 10.9 ms | 4.09× |
| game_setters | 28.0 ms | 6.7 ms | 4.17× | 28.2 ms | 4.7 ms | 6.06× | 5.4 ms | 5.20× |
| game_instances | 28.2 ms | 16.2 ms | 1.75× | 27.7 ms | 13.8 ms | 2.01× | 20.3 ms | 1.37× |
| game_script_values | 17.7 ms | 9.2 ms | 1.92× | 18.1 ms | 7.1 ms | 2.56× | 10.4 ms | 1.74× |
| engine_defaults | 18.1 ms | 12.7 ms | 1.42× | 16.4 ms | 10.9 ms | 1.50× | 12.3 ms | 1.33× |
| engine_heap_results | 91.3 ms | 50.8 ms | 1.80× | 87.5 ms | 46.0 ms | 1.90× | 58.2 ms | 1.51× |
| game_folded_constants | 227.0 ms | 4.9 ms | 46.42× | 226.2 ms | 4.2 ms | 53.22× | 3.0 ms | 75.90× |
| game_folded_divisors | 78.3 ms | 2.3 ms | 33.98× | 78.9 ms | 2.0 ms | 39.05× | 2.0 ms | 38.86× |
| game_packed_temporaries | 17.6 ms | 4.2 ms | 4.17× | 17.5 ms | 3.2 ms | 5.53× | 4.0 ms | 4.34× |
| game_typed_checks | 16.7 ms | 3.5 ms | 4.77× | 16.8 ms | 2.7 ms | 6.24× | 3.9 ms | 4.34× |
| game_scripted_props | 80.2 ms | 29.2 ms | 2.75× | 81.8 ms | 28.3 ms | 2.89× | 39.2 ms | 2.09× |
| game_sieve | 1371.7 ms | 57.6 ms | 23.81× | 1370.1 ms | 55.9 ms | 24.49× | 70.5 ms | 19.44× |
| game_sieve_untyped | 1908.2 ms | 71.9 ms | 26.54× | 1907.5 ms | 70.6 ms | 27.03× | 70.4 ms | 27.08× |
| game_sieve_array | 1403.9 ms | 53.1 ms | 26.46× | 1408.0 ms | 50.0 ms | 28.13× | 50.7 ms | 27.76× |
| untyped_len | 66.7 ms | 23.6 ms | 2.82× | 66.1 ms | 20.2 ms | 3.28× | 20.5 ms | 3.22× |
| game_untyped_filter | 116.9 ms | 14.3 ms | 8.20× | 117.8 ms | 6.2 ms | 19.07× | 7.0 ms | 16.94× |
| game_untyped_counts | 63.8 ms | 1.8 ms | 34.87× | 63.1 ms | 0.3 ms | 213.88× | 0.3 ms | 210.32× |
| game_local_branches | 12.6 ms | 2.0 ms | 6.12× | 12.4 ms | 1.3 ms | 9.72× | 1.1 ms | 11.01× |
| game_untyped_clamps | 85.2 ms | 1.3 ms | 66.80× | 84.6 ms | 0.8 ms | 111.28× | 0.8 ms | 112.01× |
| game_untyped_int_utilities | 47.7 ms | 4.7 ms | 10.10× | 47.7 ms | 3.5 ms | 13.69× | 4.8 ms | 10.04× |
| game_untyped_vectors | 44.5 ms | 5.3 ms | 8.34× | 43.0 ms | 5.2 ms | 8.32× | 5.2 ms | 8.25× |
| game_untyped_packed_loops | 76.8 ms | 17.7 ms | 4.34× | 76.3 ms | 11.1 ms | 6.88× | 13.9 ms | 5.47× |
| grit_sum_to | 169.7 ms | < 0.1 ms | > 1696× | 169.7 ms | < 0.1 ms | > 1696× | < 0.1 ms | > 1696× |
| grit_collatz_steps | 1305.0 ms | 50.5 ms | 25.83× | 1307.5 ms | 26.6 ms | 49.22× | 26.6 ms | 49.09× |
| grit_count_primes | 197.8 ms | 4.7 ms | 41.82× | 200.9 ms | 4.6 ms | 43.91× | 4.6 ms | 43.96× |
| grit_mandelbrot | 368.5 ms | 5.1 ms | 72.04× | 368.2 ms | 3.9 ms | 94.79× | 3.9 ms | 94.66× |
| grit_particles | 38.7 ms | 5.6 ms | 6.86× | 37.4 ms | 4.4 ms | 8.54× | 5.1 ms | 7.34× |
| grit_build_text | 20.0 ms | 15.0 ms | 1.33× | 17.5 ms | 11.1 ms | 1.57× | 13.5 ms | 1.29× |
| grit_count_keys | 84.5 ms | 21.7 ms | 3.90× | 86.2 ms | 21.4 ms | 4.03× | 22.2 ms | 3.88× |
| grit_spawn_nodes | 20.7 ms | 19.5 ms | 1.06× | 18.8 ms | 16.7 ms | 1.12× | 21.7 ms | 0.87× |
| grit_node_properties | 79.6 ms | 46.0 ms | 1.73× | 83.6 ms | 44.8 ms | 1.87× | 56.1 ms | 1.49× |
| grit_self_properties | 80.4 ms | 36.4 ms | 2.21× | 82.8 ms | 35.0 ms | 2.37× | 54.8 ms | 1.51× |

## Method

`python3 tools/bench.py` exports `tests/bench` for macOS in
release twice: interpreted (Godot's stock release template, scripts as
GDScript) and compiled (the GDNC export plugin). Each app runs five times by default (nine for the table
above), interpreted and compiled runs alternating so that drift in the
machine's speed falls on both, and calls every benchmark six times per run. The
desktop table shows the median of the later calls: the first differs little
there (a geometric mean of 6.37× on the first call, 6.40× on later ones).
The web table shows both. Every call's result must be identical in both
builds (compared on each build's first run), or the run fails. Tables before
2026-12-16 timed one call per run.

# History

The figures before the latest, and what changed since. Every earlier
measurement, newest first, is in [benchmarks-history.md](benchmarks-history.md),
with the work behind each speed-up (code placement among it).

## Dictionary lookups always inline (2026-12-21)

The native Dictionary lookup for int and StringName keys is now always
inlined where a key's type is checked (`dictionary_element()`), as is
`Dictionary.has()` beside `get()`. Before, clang's own choice
sat just under its limit (a cost of 320 against 325): it left the lookup
out of line in some compiled scripts' `for key in dict`, `dict[key]` and
`has()`, and a different build flag or a small edit tipped the runtime's
own copies out of line too. String keys keep their out-of-line lookup.

Interleaved A/B against the previous build (five runs each, macOS arm64):

| Benchmark | Before | After | Change |
| --- | ---: | ---: | ---: |
| grit_count_keys | 10.0 ms | 6.6 ms | −34.6 % |
| untyped_logic | 20.8 ms | 19.3 ms | −7.3 % |
| dict_name_keys | 2.2 ms | 2.1 ms | −6.8 % |
| dict_get_default | 12.2 ms | 11.7 ms | −4.5 % |

Geometric mean over all benchmarks −0.65 % (three A/B rounds of this
work, −0.62 % to −0.68 %).

Not adopted: release builds at a real `-O3`. zig passes clang `-O2` for
both `-O2` and `-O3` (`zig c++ -###` shows it), so release code has
always been built at `-O2`; `-Xclang -O3` reaches clang. Measured with
`layout_bench.py` (five layouts, 45 pairs) on top of the change above and
with `get_named()` kept out of line, it gained 2.0 to 2.4 % over all
benchmarks (game_folded_divisors −68 %, game_sieve_array −10 %,
dynamic_calls −9 %), but game_typed_paths (+4.1 %), game_self_lambdas
(+3.8 %), untyped_len (+3.3 %) and game_loops (+1.9 %) took longer at
every layout. Their inlining and every optimisation remark clang records
are the same at both levels, so no targeted fix was found. It was this
work that showed how close the Dictionary lookup's inlining was to its
limit.

## Integer text, strided writes, dictionary updates, property dispatch and awaits (2026-12-20)

The work of 1.0.0-rc6.4: `str()` of an int writes its digits directly, and
a range loop appending integer strings to a local PackedStringArray joined
once writes into the final String (release builds); packed-array writes at
a fixed step are grouped, a repeated array read is kept, and
`counts[key] += 1` on a local Dictionary looks the key up once; engine
properties of objects without a script are read and written directly;
`"Name%d" % i` with one plain `%d` is formatted directly and duplication
skips the script's property table for names it lacks; and `await` on the
script's own signal connects without a temporary Signal.

Against the table measured that morning (nine runs each, the same
machine):

| Benchmark | Compiled before | After | Before vs interpreted | After |
| --- | ---: | ---: | ---: | ---: |
| grit_build_text | 10.0 ms | 4.4 ms | 1.22× | 2.71× |
| game_sieve_untyped | 21.4 ms | 14.8 ms | 52.83× | 76.37× |
| game_sieve | 22.0 ms | 15.2 ms | 33.11× | 47.94× |
| grit_count_keys | 12.4 ms | 9.7 ms | 3.90× | 4.94× |
| dict_typed | 4.5 ms | 3.5 ms | 2.79× | 3.58× |
| dict_string_keys | 4.7 ms | 3.8 ms | 2.87× | 3.61× |
| grit_spawn_nodes | 12.8 ms | 9.3 ms | 1.12× | 1.54× |
| game_scripted_props | 15.5 ms | 12.9 ms | 2.13× | 2.59× |
| node_properties | 8.6 ms | 7.4 ms | 1.85× | 2.15× |
| game_await | 8.2 ms | 7.7 ms | 1.14× | 1.22× |

Over all benchmarks the geometric mean went from 6.18× to 6.40× (first
calls 6.14× to 6.37×).

## Latest figures before the work of 2026-12-20 evening

The figures of 1.0.0-rc6.3.

Machine: Apple M4 (macOS). Godot 4.8.stable, measured 2026-12-20 09:57 GMT.

| Benchmark | Interpreted | Compiled | Speed-up |
| --- | ---: | ---: | ---: |
| typed_int | 63.3 ms | 4.1 ms | 15.61× |
| typed_float | 42.8 ms | 4.9 ms | 8.66× |
| untyped_logic | 79.2 ms | 20.7 ms | 3.82× |
| vector_math | 17.6 ms | 8.4 ms | 2.10× |
| node_properties | 15.8 ms | 8.6 ms | 1.85× |
| engine_calls | 9.2 ms | 6.5 ms | 1.42× |
| typed_builtin | 8.9 ms | 2.6 ms | 3.42× |
| indexing | 30.9 ms | 1.9 ms | 16.41× |
| dynamic_calls | 14.5 ms | 1.9 ms | 7.69× |
| signal_dispatch | 34.9 ms | 16.6 ms | 2.11× |
| typed_calls | 45.2 ms | 2.7 ms | 16.50× |
| cross_script_calls | 43.2 ms | 2.7 ms | 15.86× |
| mixed_overrides | 32.6 ms | 2.8 ms | 11.72× |
| member_leaf | 36.8 ms | 0.6 ms | 58.74× |
| packed_argument | 23.7 ms | 0.6 ms | 38.20× |
| coroutine_buffer | 15.2 ms | 3.7 ms | 4.08× |
| game_members | 8.6 ms | 0.5 ms | 16.23× |
| game_copies | 4.3 ms | 1.4 ms | 3.16× |
| game_typed_arrays | 20.1 ms | 0.4 ms | 53.98× |
| game_typed_paths | 7.3 ms | 1.6 ms | 4.46× |
| game_object_calls | 31.9 ms | 2.7 ms | 11.67× |
| game_conversions | 23.8 ms | 7.2 ms | 3.30× |
| game_loops | 24.9 ms | 6.1 ms | 4.08× |
| game_match | 55.4 ms | 2.0 ms | 27.98× |
| game_values | 22.3 ms | 5.2 ms | 4.28× |
| game_helpers | 131.3 ms | 12.8 ms | 10.22× |
| game_untyped_members | 26.9 ms | 5.5 ms | 4.89× |
| game_strings | 26.1 ms | 12.4 ms | 2.11× |
| game_grid | 19.5 ms | 0.4 ms | 52.25× |
| game_packed | 20.0 ms | 0.6 ms | 34.33× |
| game_names | 26.8 ms | 8.5 ms | 3.17× |
| game_text_arguments | 45.2 ms | 5.8 ms | 7.78× |
| game_vectors | 11.9 ms | 1.1 ms | 10.75× |
| game_shape_methods | 17.4 ms | 1.3 ms | 13.18× |
| game_ui | 9.9 ms | 6.0 ms | 1.64× |
| game_validity | 59.2 ms | 16.4 ms | 3.62× |
| game_object_compare | 31.8 ms | 8.8 ms | 3.60× |
| game_hierarchy | 36.9 ms | 7.5 ms | 4.93× |
| dict_string_keys | 13.6 ms | 4.7 ms | 2.87× |
| dict_name_keys | 7.4 ms | 2.5 ms | 2.99× |
| dict_typed | 12.6 ms | 4.5 ms | 2.79× |
| dict_iterate | 6.7 ms | 2.5 ms | 2.64× |
| dict_get_default | 46.5 ms | 12.2 ms | 3.81× |
| untyped_containers | 35.9 ms | 11.0 ms | 3.27× |
| script_engine_props | 18.6 ms | 8.3 ms | 2.23× |
| engine_object_calls | 10.8 ms | 4.1 ms | 2.65× |
| game_autoloads | 14.3 ms | 3.7 ms | 3.92× |
| game_spawn | 12.4 ms | 2.9 ms | 4.24× |
| game_typed_literals | 18.3 ms | 6.9 ms | 2.66× |
| game_typed_loops | 11.0 ms | 1.1 ms | 10.14× |
| game_utilities | 28.2 ms | 4.0 ms | 7.02× |
| game_callables | 9.3 ms | 4.0 ms | 2.30× |
| game_casts | 9.5 ms | 2.1 ms | 4.59× |
| game_coroutines | 14.6 ms | 2.9 ms | 5.02× |
| game_duplicate | 9.9 ms | 8.4 ms | 1.18× |
| game_lambdas | 14.1 ms | 7.4 ms | 1.92× |
| game_self_lambdas | 10.6 ms | 4.5 ms | 2.38× |
| game_variant_utilities | 20.4 ms | 2.6 ms | 7.74× |
| engine_variant_args | 14.7 ms | 9.3 ms | 1.59× |
| game_await | 9.4 ms | 8.2 ms | 1.14× |
| game_self_args | 10.7 ms | 2.6 ms | 4.16× |
| game_member_lines | 18.4 ms | 1.7 ms | 10.86× |
| game_untyped_values | 25.1 ms | 4.9 ms | 5.14× |
| game_setters | 15.3 ms | 2.3 ms | 6.78× |
| game_instances | 20.8 ms | 11.9 ms | 1.75× |
| game_script_values | 13.0 ms | 4.6 ms | 2.82× |
| engine_defaults | 12.4 ms | 9.5 ms | 1.31× |
| engine_heap_results | 52.8 ms | 27.8 ms | 1.90× |
| game_folded_constants | 108.6 ms | 2.7 ms | 40.31× |
| game_folded_divisors | 43.8 ms | 2.0 ms | 21.97× |
| game_packed_temporaries | 10.5 ms | 2.3 ms | 4.57× |
| game_typed_checks | 9.9 ms | 1.8 ms | 5.49× |
| game_scripted_props | 33.0 ms | 15.5 ms | 2.13× |
| game_sieve | 728.3 ms | 22.0 ms | 33.11× |
| game_sieve_untyped | 1129.2 ms | 21.4 ms | 52.83× |
| game_sieve_array | 912.7 ms | 49.6 ms | 18.40× |
| untyped_len | 45.1 ms | 14.1 ms | 3.20× |
| game_untyped_filter | 61.0 ms | 4.3 ms | 14.04× |
| game_untyped_counts | 35.4 ms | 0.1 ms | 254.38× |
| game_local_branches | 7.4 ms | 0.7 ms | 10.88× |
| game_untyped_clamps | 35.0 ms | 0.8 ms | 42.05× |
| game_untyped_int_utilities | 18.5 ms | 2.1 ms | 8.68× |
| game_untyped_vectors | 20.4 ms | 3.2 ms | 6.29× |
| game_untyped_packed_loops | 51.4 ms | 8.6 ms | 5.95× |
| grit_sum_to | 101.5 ms | < 0.1 ms | > 1015× |
| grit_collatz_steps | 756.0 ms | 16.6 ms | 45.45× |
| grit_count_primes | 109.5 ms | 4.9 ms | 22.29× |
| grit_mandelbrot | 188.9 ms | 2.8 ms | 67.22× |
| grit_particles | 19.0 ms | 2.5 ms | 7.64× |
| grit_build_text | 12.2 ms | 10.0 ms | 1.22× |
| grit_count_keys | 48.5 ms | 12.4 ms | 3.90× |
| grit_spawn_nodes | 14.4 ms | 12.8 ms | 1.12× |
| grit_node_properties | 44.9 ms | 22.7 ms | 1.98× |
| grit_self_properties | 29.7 ms | 16.3 ms | 1.82× |
