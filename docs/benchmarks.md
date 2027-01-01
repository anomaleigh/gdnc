# Benchmarks

How much faster a GDNC-compiled game runs than the same game interpreted,
measured on what players run: release exports (requirements.md §6.6).

## Latest: release exports

Written by `python3 tools/bench.py --write docs/benchmarks.md`.
Times are of later calls, once settled ([method](#method)).

**6.5× faster on average** (geometric mean of every benchmark but
grit_sum_to, which takes no measurable time compiled). By category (§6.6):

- **Typed maths** (typed_int, typed_float, typed_calls, vector_math,
  indexing, typed_builtin): 2.1–16× faster than the interpreter.
- **Untyped logic** (untyped_logic, dynamic_calls, untyped_containers):
  3.3–7.8× faster. In release builds a call by name on an object with a
  compiled script calls its method directly (dynamic_calls).
- **Signals into script methods** (signal_dispatch): 2.1× faster.
- **Engine-heavy code** (node_properties, engine_calls): 1.4–2.1× faster.
  Engine properties are read and written through their getters and
  setters directly where that is exactly what the lookup by name would do
  (no `_get`/`_set` on the object's script), and release builds call
  engine methods without re-validating the object, as the interpreter's
  release build does. Most of the remaining time is in the engine itself.
  Engine properties of an object whose own script is compiled
  (script_engine_props) are 2.4× faster, with the object in an untyped
  local that only ever holds one type; reached through a variable of their
  engine class (game_scripted_props), 2.5×.
- **Game-shaped code** (the `game_*` benchmarks: script-typed members and
  calls, copies, typed arrays, conversions, loops, `match`, values built
  from components, helper functions, members by name, Strings, grid
  maths, packed arrays, names compared, constant text passed to
  functions, 3D maths, user-interface text,
  objects checked for validity, methods through a class hierarchy,
  rectangles, directions and bases changed by their own methods, a
  packed array kept from a function's result, a typed Array of a script
  class taken from an untyped value): 1.7–58× faster. The least gain is
  where most of the time is the engine's own work: user-interface text and
  names passed to and from the engine (game_ui, 1.70×) and Strings copied
  around (game_strings, 2.00×).
- **Calls between scripts** (cross_script_calls: small integer functions
  of another script; mixed_overrides: overridden methods; member_leaf:
  members read around a call to a small helper; packed_argument: a packed
  array passed to a function that only reads it; coroutine_buffer: arrays
  held across an `await`): 3.9–58× faster (cross_script_calls 16×,
  mixed_overrides 12×, member_leaf 58×, packed_argument 38×,
  coroutine_buffer 3.9×).
- **Dictionaries** (the `dict_*` benchmarks: String, StringName and typed
  keys, iteration): 2.6–3.7× faster. Reads with int, StringName and
  String keys find the entry in the engine's memory, and so do writes to
  a key that is already there; new keys are added by the engine. `get()`
  with a default that is a new Array or Dictionary (dict_get_default) is
  4.1× faster: the default is only built when the key is missing.
- **Common patterns** (engine methods returning objects, autoloads, a
  scripted scene instantiated, typed literals, typed loops, utility
  functions, a lambda called, casts, coroutines, a node duplicated):
  1.20–9.7× faster. The least gain is a scripted node duplicated
  (game_duplicate, 1.20×), mostly the engine's own copying.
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
  engine methods given their defaults (engine_defaults, 1.30×), mostly the
  engine's own work.
- **Built-in calls that no longer enter the engine**: `front()`, `back()`,
  `has()` and `find()` of Arrays (game_array_reads) are 5.7× faster, and
  `begins_with()` and `ends_with()` of Strings and StringNames, with
  `length()` and `is_empty()` of StringNames (game_text_tests), 3.3×.
- **Variables whose setter emits a signal**, read by other scripts
  (game_watched_values): 7.6× faster.
- **Constants Godot folds** (game_folded_constants, game_folded_divisors:
  math functions and `**` of constants): 22–40× faster. Their value can
  depend on the machine, so compiled code computes them once on the
  device, as the interpreter does when it loads the script.
- **A sieve of Eratosthenes** (primes up to 20,000,000 in packed arrays,
  as a user wrote one to compare GDNC with C++): typed (game_sieve)
  48× faster, untyped (game_sieve_untyped) 77× faster. Typed, the loops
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
  through an `if`): 3.2–260× faster (game_untyped_filter 14×,
  game_untyped_counts 260×, game_untyped_clamps 49×,
  game_untyped_int_utilities 8.6×, game_untyped_vectors 6.3×,
  untyped_len 3.2×, game_untyped_packed_loops 5.9×,
  game_local_branches 11×). In loops over Strings and PackedStringArrays
  each element is still a String copied as the interpreter copies it.
  An untyped local whose every value has one type (an int, a float, a
  bool, a vector, a Color...) is compiled as if declared with that type,
  wherever GDScript's own rules give the same result.
- **`self.` before every member** (self_simulation, self_simulation_untyped:
  entities moved in packed arrays): 20× faster typed, 4.2× untyped.
- **More patterns of games** (maths, colours and searches over packed
  arrays, a copy of one scaled in a loop, counting after an `if`, numbers
  negated, names compared with texts, text made with `%`, characters of a
  String, recursion, `match` and types tested): 2.0–141× faster. Two leave nearly all the work to the
  engine: `load()` of a scene already loaded (game_loads) is 1.13× faster,
  and properties set by name on an untyped node (game_property_writes) are
  1.03×.
- **Grit's benchmarks** (the `grit_*` benchmarks, ported unchanged from
  [Grit](https://github.com/DasDarki/grit) with its inputs): 1.53–66×
  faster; `grit_sum_to` is reduced to a formula by the C++ compiler. See
  [the history](benchmarks-history.md#grits-benchmarks-and-what-they-led-to-2026-11-30)
  for a comparison with Grit's published times.
- **Real projects** (`tools/real_projects_check.py`, release exports):
  battle-board's seeded computer-against-computer matches run 5.82× faster
  compiled (the board AI 5.79×, the fight AI 6.55×, the fight simulation
  7.18×).

Machine: Apple M4 (macOS). Godot 4.8.stable, measured 2026-12-31 20:56 GMT.

<!-- release results -->

| Benchmark | Interpreted | Compiled | Speed-up |
| --- | ---: | ---: | ---: |
| typed_int | 65.4 ms | 4.0 ms | 16.17× |
| typed_float | 42.7 ms | 4.9 ms | 8.75× |
| untyped_logic | 79.2 ms | 19.4 ms | 4.08× |
| vector_math | 17.6 ms | 8.4 ms | 2.11× |
| node_properties | 15.9 ms | 7.6 ms | 2.09× |
| engine_calls | 9.2 ms | 6.7 ms | 1.37× |
| typed_builtin | 9.0 ms | 2.6 ms | 3.42× |
| indexing | 30.9 ms | 1.9 ms | 16.39× |
| dynamic_calls | 14.5 ms | 1.9 ms | 7.72× |
| signal_dispatch | 35.3 ms | 16.5 ms | 2.15× |
| typed_calls | 45.4 ms | 2.7 ms | 16.59× |
| cross_script_calls | 43.7 ms | 2.7 ms | 16.47× |
| mixed_overrides | 32.9 ms | 2.8 ms | 11.89× |
| member_leaf | 36.7 ms | 0.6 ms | 58.07× |
| packed_argument | 23.5 ms | 0.6 ms | 37.75× |
| coroutine_buffer | 15.2 ms | 3.8 ms | 3.98× |
| game_members | 8.7 ms | 0.5 ms | 16.30× |
| game_copies | 4.4 ms | 1.4 ms | 3.17× |
| game_typed_arrays | 21.2 ms | 0.4 ms | 56.62× |
| game_typed_paths | 7.2 ms | 1.6 ms | 4.43× |
| game_object_calls | 31.9 ms | 2.7 ms | 11.73× |
| game_conversions | 23.5 ms | 7.1 ms | 3.30× |
| game_loops | 24.9 ms | 6.1 ms | 4.08× |
| game_match | 55.4 ms | 2.1 ms | 26.53× |
| game_values | 22.3 ms | 5.1 ms | 4.40× |
| game_helpers | 130.2 ms | 12.7 ms | 10.21× |
| game_untyped_members | 26.9 ms | 5.5 ms | 4.90× |
| game_strings | 26.1 ms | 13.0 ms | 2.01× |
| game_grid | 19.4 ms | 0.4 ms | 51.85× |
| game_packed | 20.1 ms | 0.6 ms | 34.54× |
| game_self_members | 12.5 ms | 1.0 ms | 12.68× |
| game_self_untyped | 5.2 ms | 1.9 ms | 2.72× |
| game_recursion | 7.8 ms | 0.3 ms | 25.61× |
| game_names | 26.5 ms | 7.4 ms | 3.57× |
| game_text_arguments | 45.4 ms | 5.6 ms | 8.04× |
| game_vectors | 11.9 ms | 1.1 ms | 10.74× |
| game_shape_methods | 17.5 ms | 1.3 ms | 13.28× |
| game_ui | 10.0 ms | 5.8 ms | 1.73× |
| game_validity | 59.7 ms | 16.5 ms | 3.62× |
| game_object_compare | 32.3 ms | 8.8 ms | 3.69× |
| game_hierarchy | 37.5 ms | 7.5 ms | 5.01× |
| dict_string_keys | 13.6 ms | 3.8 ms | 3.62× |
| dict_name_keys | 7.3 ms | 2.1 ms | 3.54× |
| dict_typed | 12.6 ms | 3.5 ms | 3.56× |
| dict_iterate | 6.8 ms | 2.5 ms | 2.66× |
| dict_get_default | 46.2 ms | 11.3 ms | 4.08× |
| untyped_containers | 35.9 ms | 10.9 ms | 3.29× |
| script_engine_props | 18.6 ms | 7.8 ms | 2.38× |
| engine_object_calls | 11.0 ms | 4.1 ms | 2.67× |
| game_autoloads | 14.4 ms | 3.7 ms | 3.88× |
| game_spawn | 12.3 ms | 3.0 ms | 4.14× |
| game_typed_literals | 18.4 ms | 6.6 ms | 2.78× |
| game_typed_loops | 11.1 ms | 1.1 ms | 9.75× |
| game_utilities | 28.6 ms | 3.9 ms | 7.27× |
| game_callables | 9.3 ms | 4.3 ms | 2.15× |
| game_casts | 9.7 ms | 2.0 ms | 4.97× |
| game_coroutines | 14.7 ms | 3.0 ms | 4.90× |
| game_duplicate | 9.9 ms | 8.3 ms | 1.19× |
| game_lambdas | 14.2 ms | 7.4 ms | 1.92× |
| game_self_lambdas | 10.6 ms | 4.5 ms | 2.36× |
| game_variant_utilities | 20.5 ms | 2.6 ms | 7.76× |
| engine_variant_args | 14.8 ms | 9.2 ms | 1.60× |
| game_await | 9.5 ms | 8.3 ms | 1.14× |
| game_self_args | 10.7 ms | 2.7 ms | 3.96× |
| game_member_lines | 18.5 ms | 1.7 ms | 10.86× |
| game_untyped_values | 25.0 ms | 4.8 ms | 5.24× |
| game_setters | 15.5 ms | 2.3 ms | 6.87× |
| game_instances | 20.9 ms | 12.0 ms | 1.75× |
| game_script_values | 13.1 ms | 4.8 ms | 2.75× |
| engine_defaults | 12.4 ms | 9.6 ms | 1.29× |
| engine_heap_results | 52.9 ms | 29.7 ms | 1.78× |
| game_folded_constants | 107.8 ms | 2.7 ms | 39.82× |
| game_folded_divisors | 44.0 ms | 2.0 ms | 22.03× |
| game_packed_temporaries | 10.5 ms | 2.2 ms | 4.69× |
| game_typed_checks | 9.9 ms | 1.8 ms | 5.54× |
| game_scripted_props | 33.2 ms | 13.5 ms | 2.46× |
| game_sieve | 724.7 ms | 15.1 ms | 47.94× |
| game_sieve_untyped | 1131.6 ms | 14.7 ms | 76.78× |
| game_sieve_array | 913.6 ms | 45.9 ms | 19.88× |
| untyped_len | 45.2 ms | 14.1 ms | 3.21× |
| game_untyped_filter | 60.7 ms | 4.2 ms | 14.53× |
| game_untyped_counts | 35.4 ms | 0.1 ms | 258.68× |
| game_local_branches | 7.4 ms | 0.7 ms | 10.92× |
| game_untyped_clamps | 35.1 ms | 0.7 ms | 50.07× |
| game_untyped_int_utilities | 18.5 ms | 2.2 ms | 8.42× |
| game_untyped_vectors | 20.4 ms | 3.2 ms | 6.40× |
| game_untyped_packed_loops | 51.6 ms | 8.7 ms | 5.92× |
| game_counts_after_if | 32.0 ms | 0.2 ms | 140.47× |
| game_untyped_negation | 79.8 ms | 36.0 ms | 2.22× |
| game_packed_copies | 32.1 ms | 0.9 ms | 36.84× |
| game_mixed_names | 20.9 ms | 5.3 ms | 3.94× |
| game_dictionary_names | 27.6 ms | 13.7 ms | 2.02× |
| game_property_writes | 6.8 ms | 6.6 ms | 1.03× |
| game_type_tests | 5.7 ms | 2.9 ms | 1.96× |
| game_loads | 4.4 ms | 3.9 ms | 1.13× |
| game_choices | 28.9 ms | 4.9 ms | 5.96× |
| game_characters | 8.4 ms | 2.1 ms | 3.97× |
| game_packed_maths | 13.3 ms | 0.3 ms | 49.88× |
| game_packed_colors | 16.2 ms | 0.4 ms | 40.22× |
| game_packed_search | 33.5 ms | 7.1 ms | 4.75× |
| game_watched_values | 11.0 ms | 1.4 ms | 7.64× |
| game_array_reads | 19.0 ms | 3.4 ms | 5.66× |
| game_text_tests | 9.1 ms | 2.8 ms | 3.26× |
| game_text_formats | 36.9 ms | 6.4 ms | 5.76× |
| self_simulation | 67.4 ms | 3.3 ms | 20.33× |
| self_simulation_untyped | 93.3 ms | 22.3 ms | 4.18× |
| grit_sum_to | 97.7 ms | < 0.1 ms | > 977× |
| grit_collatz_steps | 762.5 ms | 16.8 ms | 45.34× |
| grit_count_primes | 110.0 ms | 4.8 ms | 22.77× |
| grit_mandelbrot | 189.1 ms | 2.8 ms | 67.46× |
| grit_particles | 19.0 ms | 2.5 ms | 7.54× |
| grit_build_text | 12.3 ms | 4.1 ms | 2.96× |
| grit_count_keys | 48.5 ms | 6.6 ms | 7.38× |
| grit_spawn_nodes | 14.2 ms | 9.3 ms | 1.52× |
| grit_node_properties | 45.1 ms | 21.2 ms | 2.13× |
| grit_self_properties | 30.6 ms | 16.4 ms | 1.87× |

What to expect from a real game (§6.6): typed code doing heavy computation
gains most; untyped logic runs about 3 to 7 times faster; code that mostly
calls the engine 1.4 to 2.1 times, as most of its time is spent there. `gdnc report` lists the untyped places that
gain least, with how to type them.

One fix since rc6.8 costs time on purpose. A temporary holding a packed
array or another container is now cleared at the end of each statement, as
Godot clears it, so that a failed read in a release build gives null and
not an earlier line's container. A loop can then no longer reuse that
temporary's storage from one pass to the next, which costs about 9 % in
engine_heap_results (`var points := node.points`) and game_strings (packed
arrays read from an Array), at every code placement measured; both stay
about 1.8 and 2.0 times as fast as interpreted, and the median of all the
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

Benchmarks measured 2026-12-30 on Godot 4.8 stable, in headless Chrome 159
on an M4 Mac, with `python3 tools/web_bench.py`; every result matched the
interpreted game's. Safari and Firefox were measured on 2026-12-20, over the
93 benchmarks of that day; battle-board's matches and download sizes on
2026-12-17.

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
measurable time compiled), compiled code linked in is 6.1× faster on the
first call and 7.1× on later ones (6.1× and 7.0× with threads), and beside
the engine 5.3× and 6.2×. Linked in, on later calls, typed maths is 2.8–22×
faster, untyped logic 3.1–14×, signals into script methods 2.0× and
engine-heavy code 1.4–2.8×. Loops the release compiler vectorises are not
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
compiled on both, 28× faster than interpreted on the web and 20× on macOS.

**Code that mostly calls the engine** gains least, as on desktop, since
most of its time is the engine's own work: `await` on a signal
(game_await), properties set by name on an untyped node
(game_property_writes), `load()` of a scene already loaded (game_loads),
nodes created and added one by one (grit_spawn_nodes), a scripted node
duplicated (game_duplicate). The table has their figures.

**Download size.** battle-board (140 scripts), single-threaded, gzipped:
13.2 MB of WebAssembly linked in, 14.2 MB beside the engine, and 9.6 MB
interpreted.

Single-threaded (Godot's default for web exports), median of five, linked
into the engine except where the last two columns say beside:

| Benchmark | First call, interpreted | Compiled | Speed-up | Later calls, interpreted | Compiled | Speed-up | Beside, later calls | Speed-up |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| typed_int | 270.7 ms | 6.9 ms | 39.48× | 108.6 ms | 6.7 ms | 16.28× | 6.5 ms | 16.61× |
| typed_float | 221.3 ms | 5.3 ms | 41.83× | 76.2 ms | 4.9 ms | 15.58× | 4.9 ms | 15.60× |
| untyped_logic | 133.5 ms | 31.0 ms | 4.30× | 133.1 ms | 29.2 ms | 4.56× | 27.0 ms | 4.93× |
| vector_math | 80.0 ms | 11.3 ms | 7.08× | 29.3 ms | 10.6 ms | 2.76× | 11.4 ms | 2.57× |
| node_properties | 57.2 ms | 12.6 ms | 4.55× | 26.7 ms | 9.4 ms | 2.84× | 18.9 ms | 1.42× |
| engine_calls | 20.1 ms | 14.8 ms | 1.36× | 19.2 ms | 13.8 ms | 1.39× | 21.1 ms | 0.91× |
| typed_builtin | 35.8 ms | 4.8 ms | 7.42× | 14.1 ms | 3.3 ms | 4.23× | 6.6 ms | 2.13× |
| indexing | 144.4 ms | 4.3 ms | 33.27× | 48.9 ms | 4.0 ms | 12.26× | 5.0 ms | 9.80× |
| dynamic_calls | 23.1 ms | 2.3 ms | 9.86× | 20.6 ms | 1.4 ms | 14.38× | 2.2 ms | 9.42× |
| signal_dispatch | 65.7 ms | 35.3 ms | 1.86× | 64.0 ms | 32.8 ms | 1.95× | 39.4 ms | 1.62× |
| typed_calls | 69.5 ms | 3.2 ms | 21.91× | 64.0 ms | 2.9 ms | 22.20× | 2.9 ms | 21.90× |
| cross_script_calls | 60.0 ms | 2.9 ms | 20.70× | 58.1 ms | 2.7 ms | 21.25× | 2.8 ms | 20.87× |
| mixed_overrides | 59.4 ms | 5.6 ms | 10.53× | 59.1 ms | 4.7 ms | 12.60× | 4.8 ms | 12.20× |
| member_leaf | 65.0 ms | 1.3 ms | 49.83× | 60.5 ms | 1.0 ms | 61.11× | 1.1 ms | 56.02× |
| packed_argument | 49.1 ms | 1.3 ms | 37.75× | 35.2 ms | 0.9 ms | 37.85× | 1.1 ms | 30.75× |
| coroutine_buffer | 23.8 ms | 9.1 ms | 2.62× | 21.6 ms | 7.1 ms | 3.04× | 7.4 ms | 2.91× |
| game_members | 23.4 ms | 1.5 ms | 15.85× | 14.0 ms | 0.9 ms | 15.17× | 1.0 ms | 14.25× |
| game_copies | 7.5 ms | 4.2 ms | 1.78× | 6.2 ms | 1.9 ms | 3.28× | 2.7 ms | 2.34× |
| game_typed_arrays | 106.4 ms | 1.0 ms | 104.33× | 33.7 ms | 0.7 ms | 45.59× | 0.7 ms | 50.74× |
| game_typed_paths | 11.5 ms | 2.7 ms | 4.28× | 11.9 ms | 2.1 ms | 5.55× | 2.1 ms | 5.52× |
| game_object_calls | 54.2 ms | 5.7 ms | 9.56× | 54.1 ms | 4.9 ms | 11.08× | 5.0 ms | 10.92× |
| game_conversions | 48.8 ms | 7.4 ms | 6.55× | 46.6 ms | 7.0 ms | 6.67× | 7.1 ms | 6.57× |
| game_loops | 40.8 ms | 8.4 ms | 4.86× | 40.4 ms | 8.1 ms | 5.00× | 8.6 ms | 4.67× |
| game_match | 108.9 ms | 5.4 ms | 20.00× | 105.4 ms | 4.5 ms | 23.21× | 3.8 ms | 27.84× |
| game_values | 114.4 ms | 8.6 ms | 13.29× | 39.6 ms | 7.7 ms | 5.16× | 8.3 ms | 4.77× |
| game_helpers | 216.4 ms | 25.2 ms | 8.57× | 212.7 ms | 24.6 ms | 8.65× | 28.0 ms | 7.59× |
| game_untyped_members | 50.1 ms | 10.9 ms | 4.57× | 51.1 ms | 8.9 ms | 5.76× | 11.5 ms | 4.44× |
| game_strings | 48.2 ms | 22.8 ms | 2.11× | 48.2 ms | 22.9 ms | 2.11× | 22.5 ms | 2.14× |
| game_grid | 36.6 ms | 1.2 ms | 29.98× | 34.0 ms | 1.0 ms | 34.92× | 1.2 ms | 27.35× |
| game_packed | 136.0 ms | 1.1 ms | 129.53× | 38.0 ms | 0.7 ms | 55.40× | 0.7 ms | 55.00× |
| game_self_members | 22.4 ms | 3.1 ms | 7.13× | 21.7 ms | 1.8 ms | 12.27× | 1.9 ms | 11.55× |
| game_self_untyped | 9.8 ms | 4.0 ms | 2.48× | 9.3 ms | 3.0 ms | 3.09× | 3.1 ms | 2.99× |
| game_recursion | 13.6 ms | 0.5 ms | 25.83× | 13.1 ms | 0.4 ms | 35.31× | 0.4 ms | 30.38× |
| game_names | 46.1 ms | 14.4 ms | 3.20× | 45.7 ms | 13.6 ms | 3.37× | 14.2 ms | 3.21× |
| game_text_arguments | 75.0 ms | 9.4 ms | 7.99× | 75.0 ms | 9.1 ms | 8.24× | 9.7 ms | 7.71× |
| game_vectors | 22.7 ms | 2.1 ms | 10.72× | 21.8 ms | 1.3 ms | 16.29× | 1.2 ms | 17.68× |
| game_shape_methods | 25.8 ms | 2.9 ms | 8.78× | 25.0 ms | 2.4 ms | 10.55× | 2.5 ms | 10.21× |
| game_ui | 20.6 ms | 13.3 ms | 1.54× | 17.9 ms | 9.6 ms | 1.86× | 12.0 ms | 1.49× |
| game_validity | 101.0 ms | 27.6 ms | 3.65× | 99.4 ms | 23.7 ms | 4.20× | 35.1 ms | 2.83× |
| game_object_compare | 43.1 ms | 14.3 ms | 3.02× | 43.1 ms | 13.0 ms | 3.31× | 13.4 ms | 3.21× |
| game_hierarchy | 66.4 ms | 12.3 ms | 5.38× | 66.0 ms | 10.9 ms | 6.03× | 11.8 ms | 5.57× |
| dict_string_keys | 25.5 ms | 9.0 ms | 2.83× | 24.5 ms | 7.2 ms | 3.42× | 7.2 ms | 3.41× |
| dict_name_keys | 13.7 ms | 4.9 ms | 2.77× | 13.7 ms | 4.4 ms | 3.13× | 5.1 ms | 2.69× |
| dict_typed | 24.4 ms | 8.0 ms | 3.03× | 24.0 ms | 6.7 ms | 3.61× | 6.9 ms | 3.47× |
| dict_iterate | 11.5 ms | 5.2 ms | 2.20× | 11.0 ms | 4.1 ms | 2.66× | 4.0 ms | 2.79× |
| dict_get_default | 63.9 ms | 19.5 ms | 3.28× | 63.8 ms | 18.4 ms | 3.47× | 19.4 ms | 3.29× |
| untyped_containers | 66.6 ms | 23.3 ms | 2.86× | 67.5 ms | 21.6 ms | 3.12× | 23.5 ms | 2.87× |
| script_engine_props | 41.6 ms | 12.2 ms | 3.40× | 43.2 ms | 10.7 ms | 4.05× | 16.5 ms | 2.62× |
| engine_object_calls | 21.4 ms | 11.3 ms | 1.89× | 20.4 ms | 9.7 ms | 2.10× | 13.5 ms | 1.52× |
| game_autoloads | 25.0 ms | 5.3 ms | 4.69× | 25.1 ms | 4.4 ms | 5.69× | 5.0 ms | 5.04× |
| game_spawn | 19.9 ms | 6.5 ms | 3.09× | 19.0 ms | 4.3 ms | 4.40× | 5.0 ms | 3.79× |
| game_typed_literals | 28.2 ms | 10.4 ms | 2.72× | 26.8 ms | 8.7 ms | 3.07× | 11.6 ms | 2.30× |
| game_typed_loops | 16.6 ms | 3.4 ms | 4.82× | 16.6 ms | 2.0 ms | 8.22× | 2.1 ms | 7.76× |
| game_utilities | 52.1 ms | 4.0 ms | 13.16× | 51.1 ms | 3.8 ms | 13.64× | 3.6 ms | 14.01× |
| game_callables | 18.8 ms | 10.8 ms | 1.74× | 18.5 ms | 8.2 ms | 2.26× | 12.5 ms | 1.48× |
| game_casts | 18.5 ms | 5.2 ms | 3.60× | 18.4 ms | 2.5 ms | 7.29× | 3.5 ms | 5.20× |
| game_coroutines | 22.6 ms | 6.2 ms | 3.65× | 22.6 ms | 4.8 ms | 4.74× | 4.9 ms | 4.62× |
| game_duplicate | 19.4 ms | 18.7 ms | 1.04× | 15.7 ms | 13.5 ms | 1.16× | 14.9 ms | 1.05× |
| game_lambdas | 24.5 ms | 16.3 ms | 1.50× | 23.2 ms | 13.3 ms | 1.75× | 18.2 ms | 1.28× |
| game_self_lambdas | 21.5 ms | 11.4 ms | 1.88× | 21.5 ms | 9.5 ms | 2.25× | 16.5 ms | 1.30× |
| game_variant_utilities | 56.0 ms | 4.1 ms | 13.52× | 55.7 ms | 3.1 ms | 17.78× | 3.2 ms | 17.31× |
| engine_variant_args | 28.6 ms | 20.0 ms | 1.43× | 28.1 ms | 18.1 ms | 1.56× | 23.2 ms | 1.21× |
| game_await | 14.1 ms | 15.4 ms | 0.92× | 12.4 ms | 11.0 ms | 1.12× | 14.1 ms | 0.88× |
| game_self_args | 19.1 ms | 8.0 ms | 2.39× | 18.3 ms | 6.7 ms | 2.74× | 9.2 ms | 1.98× |
| game_member_lines | 30.0 ms | 5.0 ms | 5.95× | 29.2 ms | 2.6 ms | 11.17× | 2.9 ms | 9.94× |
| game_untyped_values | 45.7 ms | 8.7 ms | 5.24× | 44.8 ms | 7.5 ms | 6.00× | 9.9 ms | 4.51× |
| game_setters | 28.0 ms | 6.6 ms | 4.22× | 27.8 ms | 4.6 ms | 6.07× | 5.7 ms | 4.89× |
| game_instances | 27.9 ms | 16.3 ms | 1.71× | 27.2 ms | 13.8 ms | 1.98× | 20.5 ms | 1.33× |
| game_script_values | 18.0 ms | 9.6 ms | 1.89× | 18.1 ms | 7.2 ms | 2.50× | 10.5 ms | 1.72× |
| engine_defaults | 18.0 ms | 12.8 ms | 1.41× | 16.3 ms | 10.9 ms | 1.50× | 11.9 ms | 1.37× |
| engine_heap_results | 86.8 ms | 55.7 ms | 1.56× | 86.4 ms | 48.3 ms | 1.79× | 66.7 ms | 1.29× |
| game_folded_constants | 224.5 ms | 5.7 ms | 39.42× | 225.1 ms | 5.2 ms | 43.25× | 3.5 ms | 64.22× |
| game_folded_divisors | 78.9 ms | 2.3 ms | 34.37× | 79.6 ms | 2.0 ms | 39.38× | 2.0 ms | 39.29× |
| game_packed_temporaries | 17.6 ms | 4.2 ms | 4.13× | 17.4 ms | 3.2 ms | 5.42× | 4.1 ms | 4.28× |
| game_typed_checks | 16.9 ms | 3.5 ms | 4.86× | 16.9 ms | 2.6 ms | 6.50× | 3.6 ms | 4.67× |
| game_scripted_props | 80.9 ms | 20.9 ms | 3.86× | 79.9 ms | 19.4 ms | 4.12× | 29.1 ms | 2.74× |
| game_sieve | 1368.2 ms | 59.6 ms | 22.96× | 1372.9 ms | 57.0 ms | 24.07× | 70.9 ms | 19.36× |
| game_sieve_untyped | 1867.9 ms | 72.0 ms | 25.96× | 1869.6 ms | 70.7 ms | 26.45× | 69.9 ms | 26.75× |
| game_sieve_array | 1411.4 ms | 52.0 ms | 27.14× | 1408.3 ms | 50.2 ms | 28.03× | 50.6 ms | 27.85× |
| untyped_len | 64.0 ms | 23.7 ms | 2.70× | 63.2 ms | 21.7 ms | 2.92× | 22.2 ms | 2.85× |
| game_untyped_filter | 113.0 ms | 14.1 ms | 8.04× | 114.7 ms | 4.2 ms | 27.22× | 4.3 ms | 26.74× |
| game_untyped_counts | 63.9 ms | 1.8 ms | 35.20× | 63.0 ms | 0.3 ms | 213.69× | 0.3 ms | 213.69× |
| game_local_branches | 12.2 ms | 2.0 ms | 5.97× | 12.4 ms | 1.2 ms | 9.94× | 1.1 ms | 11.40× |
| game_untyped_clamps | 84.4 ms | 1.3 ms | 66.43× | 83.8 ms | 0.8 ms | 110.96× | 0.8 ms | 110.23× |
| game_untyped_int_utilities | 47.1 ms | 4.8 ms | 9.86× | 46.8 ms | 3.6 ms | 13.04× | 4.7 ms | 9.98× |
| game_untyped_vectors | 43.0 ms | 5.3 ms | 8.05× | 41.7 ms | 5.1 ms | 8.17× | 5.2 ms | 8.06× |
| game_untyped_packed_loops | 76.8 ms | 17.3 ms | 4.43× | 76.7 ms | 11.1 ms | 6.93× | 13.8 ms | 5.57× |
| game_counts_after_if | 61.4 ms | 2.1 ms | 29.89× | 59.7 ms | 0.5 ms | 114.89× | 0.5 ms | 113.80× |
| game_untyped_negation | 120.2 ms | 30.0 ms | 4.00× | 119.9 ms | 29.0 ms | 4.13× | 28.7 ms | 4.18× |
| game_packed_copies | 57.8 ms | 3.1 ms | 18.69× | 57.5 ms | 1.9 ms | 30.91× | 1.9 ms | 29.63× |
| game_mixed_names | 34.7 ms | 10.0 ms | 3.46× | 34.6 ms | 9.1 ms | 3.79× | 8.9 ms | 3.87× |
| game_dictionary_names | 49.8 ms | 20.6 ms | 2.42× | 50.4 ms | 19.6 ms | 2.57× | 24.8 ms | 2.03× |
| game_property_writes | 14.1 ms | 16.0 ms | 0.88× | 14.0 ms | 14.7 ms | 0.95× | 16.9 ms | 0.83× |
| game_type_tests | 10.8 ms | 4.3 ms | 2.52× | 11.1 ms | 3.4 ms | 3.26× | 5.0 ms | 2.22× |
| game_loads | 6.4 ms | 6.5 ms | 0.99× | 5.3 ms | 4.8 ms | 1.10× | 5.7 ms | 0.92× |
| game_choices | 36.2 ms | 8.6 ms | 4.23× | 35.2 ms | 7.6 ms | 4.64× | 7.9 ms | 4.47× |
| game_characters | 12.4 ms | 4.0 ms | 3.07× | 12.1 ms | 3.4 ms | 3.53× | 4.3 ms | 2.79× |
| game_packed_maths | 23.1 ms | 1.0 ms | 24.15× | 22.6 ms | 0.5 ms | 45.62× | 0.5 ms | 44.27× |
| game_packed_colors | 32.1 ms | 2.2 ms | 14.66× | 31.6 ms | 0.7 ms | 45.12× | 0.7 ms | 45.12× |
| game_packed_search | 34.6 ms | 9.9 ms | 3.49× | 34.5 ms | 9.1 ms | 3.80× | 9.2 ms | 3.76× |
| game_text_formats | 39.5 ms | 10.8 ms | 3.65× | 40.3 ms | 9.0 ms | 4.49× | 9.8 ms | 4.12× |
| self_simulation | 116.0 ms | 7.8 ms | 14.94× | 116.1 ms | 5.8 ms | 19.98× | 6.6 ms | 17.65× |
| self_simulation_untyped | 152.9 ms | 38.0 ms | 4.03× | 156.9 ms | 33.0 ms | 4.76× | 35.0 ms | 4.48× |
| grit_sum_to | 169.1 ms | 0.0 ms | 3382.30× | 169.2 ms | 0.0 ms | 3383.00× | 0.0 ms | 3383.00× |
| grit_collatz_steps | 1304.8 ms | 50.3 ms | 25.94× | 1304.2 ms | 25.8 ms | 50.55× | 25.9 ms | 50.36× |
| grit_count_primes | 198.5 ms | 4.7 ms | 42.14× | 199.8 ms | 4.5 ms | 44.21× | 4.5 ms | 44.06× |
| grit_mandelbrot | 370.6 ms | 5.1 ms | 72.60× | 371.3 ms | 3.8 ms | 96.94× | 3.9 ms | 96.31× |
| grit_particles | 37.1 ms | 5.1 ms | 7.23× | 37.3 ms | 4.3 ms | 8.60× | 5.1 ms | 7.36× |
| grit_build_text | 20.1 ms | 15.1 ms | 1.33× | 17.5 ms | 11.8 ms | 1.48× | 14.0 ms | 1.25× |
| grit_count_keys | 84.8 ms | 18.1 ms | 4.68× | 85.0 ms | 17.5 ms | 4.85× | 16.9 ms | 5.03× |
| grit_spawn_nodes | 20.4 ms | 16.4 ms | 1.24× | 18.7 ms | 12.8 ms | 1.47× | 17.3 ms | 1.08× |
| grit_node_properties | 84.0 ms | 33.9 ms | 2.48× | 82.6 ms | 31.9 ms | 2.59× | 49.5 ms | 1.67× |
| grit_self_properties | 82.2 ms | 35.8 ms | 2.30× | 81.5 ms | 35.5 ms | 2.30× | 54.6 ms | 1.49× |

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
