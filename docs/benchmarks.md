# Benchmarks

How much faster a GDNC-compiled game runs than the same game interpreted,
measured on what players run: release exports (requirements.md §6.6).

## Latest: release exports

Written by `python3 tools/bench.py --write docs/benchmarks.md`.
Times are of later calls, once settled ([method](#method)).

**6.2× faster on average** (geometric mean of every benchmark but
grit_sum_to, which takes no measurable time compiled). By category (§6.6):

- **Typed maths** (typed_int, typed_float, typed_calls, vector_math,
  indexing, typed_builtin): 2.1–16× faster than the interpreter.
- **Untyped logic** (untyped_logic, dynamic_calls, untyped_containers):
  3.3–7.7× faster. In release builds a call by name on an object with a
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
  engine class (game_scripted_props), 2.1×.
- **Game-shaped code** (the `game_*` benchmarks: script-typed members and
  calls, copies, typed arrays, conversions, loops, `match`, values built
  from components, helper functions, members by name, Strings, grid
  maths, packed arrays, names compared, constant text passed to
  functions, 3D maths, user-interface text,
  objects checked for validity, methods through a class hierarchy,
  rectangles, directions and bases changed by their own methods, a
  packed array kept from a function's result, a typed Array of a script
  class taken from an untyped value): 1.6–54× faster. The least gain is
  where most of the time is the engine's own work: user-interface text and
  names passed to and from the engine (game_ui, 1.64×) and Strings copied
  around (game_strings, 2.11×).
- **Calls between scripts** (cross_script_calls: small integer functions
  of another script; mixed_overrides: overridden methods; member_leaf:
  members read around a call to a small helper; packed_argument: a packed
  array passed to a function that only reads it; coroutine_buffer: arrays
  held across an `await`): 4.1–59× faster (cross_script_calls 16×,
  mixed_overrides 12×, member_leaf 59×, packed_argument 38×,
  coroutine_buffer 4.1×).
- **Dictionaries** (the `dict_*` benchmarks: String, StringName and typed
  keys, iteration): 2.6–3.0× faster. Reads with int, StringName and
  String keys find the entry in the engine's memory, and so do writes to
  a key that is already there; new keys are added by the engine. `get()`
  with a default that is a new Array or Dictionary (dict_get_default) is
  3.8× faster: the default is only built when the key is missing.
- **Common patterns** (engine methods returning objects, autoloads, a
  scripted scene instantiated, typed literals, typed loops, utility
  functions, a lambda called, casts, coroutines, a node duplicated):
  1.18–10× faster. The least gain is a scripted node duplicated
  (game_duplicate, 1.18×), mostly the engine's own copying.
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
  engine methods given their defaults (engine_defaults, 1.31×), mostly the
  engine's own work.
- **Constants Godot folds** (game_folded_constants, game_folded_divisors:
  math functions and `**` of constants): 22–40× faster. Their value can
  depend on the machine, so compiled code computes them once on the
  device, as the interpreter does when it loads the script.
- **A sieve of Eratosthenes** (primes up to 20,000,000 in packed arrays,
  as a user wrote one to compare GDNC with C++): typed (game_sieve)
  33× faster, untyped (game_sieve_untyped) 53× faster. Typed, the loops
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
  arrays and a String; a local holding an int or a float on every path
  through an `if`): 3.2–250× faster (game_untyped_filter 14×,
  game_untyped_counts 250×, game_untyped_clamps 42×,
  game_untyped_int_utilities 8.7×, game_untyped_vectors 6.3×,
  untyped_len 3.2×, game_untyped_packed_loops 6.0×,
  game_local_branches 11×). In loops over Strings and PackedStringArrays
  each element is still a String copied as the interpreter copies it.
  An untyped local whose every value has one type (an int, a float, a
  bool, a vector, a Color...) is compiled as if declared with that type,
  wherever GDScript's own rules give the same result.
- **Grit's benchmarks** (the `grit_*` benchmarks, ported unchanged from
  [Grit](https://github.com/DasDarki/grit) with its inputs): 1.12–67×
  faster; `grit_sum_to` is reduced to a formula by the C++ compiler. See
  [the history](benchmarks-history.md#grits-benchmarks-and-what-they-led-to-2026-11-30)
  for a comparison with Grit's published times.
- **Real projects** (`tools/real_projects_check.py`, release exports):
  battle-board's seeded computer-against-computer matches run 5.82× faster
  compiled (the board AI 5.79×, the fight AI 6.55×, the fight simulation
  7.18×).

Machine: Apple M4 (macOS). Godot 4.8.stable, measured 2026-12-20 09:57 GMT.

<!-- release results -->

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
there (a geometric mean of 6.14× on the first call, 6.18× on later ones).
The web table shows both. Every call's result must be identical in both
builds (compared on each build's first run), or the run fails. Tables before
2026-12-16 timed one call per run.

# History

The figures before the latest, and what changed since. Every earlier
measurement, newest first, is in [benchmarks-history.md](benchmarks-history.md),
with the work behind each speed-up (code placement among it).

## Numeric recurrences, container scans, helper calls and engine dispatch (2026-12-20)

Integer recurrences interleave independent states; an untyped array built
with appends and never shared is iterated natively, and its size and
emptiness are read from its real type; a helper returning one of its
numeric arguments keeps the type at the caller; small float functions are
inlined across scripts as int ones were; engine calls on `self` reuse the
inline method cache; and a packed-array comparison checks its guards once
per span. [compiler-performance.md](compiler-performance.md) has the
paired A/B (eight runs each: 771.6 to 664.8 ms summed, 13.8 % less time)
and what was tried and left out.

Against the table measured the evening before (nine runs each, the same
machine; the release table above also includes the web change below,
which leaves macOS alone):

| Benchmark | Compiled before | After | Before vs interpreted | After |
| --- | ---: | ---: | ---: | ---: |
| game_sieve_untyped | 110.4 ms | 21.4 ms | 10.27× | 52.83× |
| game_casts | 4.4 ms | 2.1 ms | 2.17× | 4.59× |
| game_typed_loops | 2.2 ms | 1.1 ms | 4.95× | 10.14× |
| grit_collatz_steps | 27.0 ms | 16.6 ms | 28.26× | 45.45× |
| engine_heap_results | 29.8 ms | 27.8 ms | 1.76× | 1.90× |
| dynamic_calls | 2.0 ms | 1.9 ms | 7.18× | 7.69× |

Over all benchmarks the geometric mean went from 5.93× to 6.18× (first
calls 5.89× to 6.14×). game_typed_arrays and game_untyped_clamps, at
0.3–0.8 ms, moved by a tenth of a millisecond, the table's rounding.

## Vectorised loops on the web (2026-12-20)

The loop work of 2026-12-19 (independent numeric loops, contiguous and
wrapping packed-array loops, packed vectors, ordered reductions) was left
out of web release exports, which run long loops in batches. A loop it takes
now runs whole instead. `web_bench.py --batches` showed such loops faster
unbatched on the first call as well, so batching is kept only for the rest.

Headless Chrome 159, single-threaded, linked in, median of five, against the
web figures measured earlier the same day:

| Benchmark | First call before | After | Later calls before | After |
| --- | ---: | ---: | ---: | ---: |
| grit_mandelbrot | 10.5 ms | 5.1 ms | 9.8 ms | 3.9 ms |
| game_packed | 4.2 ms | 1.1 ms | 3.6 ms | 0.7 ms |
| game_untyped_counts | 2.8 ms | 1.8 ms | 2.3 ms | 0.3 ms |
| game_typed_loops | 5.9 ms | 3.4 ms | 4.7 ms | 2.0 ms |
| game_sieve | 67.6 ms | 57.6 ms | 65.8 ms | 55.9 ms |
| game_untyped_packed_loops | 20.3 ms | 17.7 ms | 14.2 ms | 11.1 ms |

The after figures also include ae00d92 (numeric recurrences, container
scans, helper calls and engine dispatch), so not every change here is this
one's: game_sieve_untyped fell from 220 to 72 ms and grit_collatz_steps from
35 to 27 ms over both. Web release conformance passed on
all four web builds.

## Ordered floating-point reductions (2026-12-19)

The release emitter batches the terms of unconditional local floating-point
sums in groups of eight. It preserves the source order of every addition,
including multiple updates within an iteration. Other uses of the accumulator
such as feedback prevent this transformation. A scalar tail handles any
remaining terms. The batch size is independent of the target SIMD width.

The initial version slowed a simple PackedFloat64Array dot product by
1.80% and 2.45% in two nine-pair trials with opposite build orders.
The final pass skips loops with at most two arithmetic operations, including
the accumulation. The simple dot product generated identical C++ to the
baseline after this change.

Nine alternating macOS ARM64 release pairs against a7aa29f matched all
94 benchmark results. Only `game_packed` changed in generated C++ and
it ran faster in every pair. ARM64 used independent scalar multiplies
in its unrolled loop. The remaining 93 medians summed to 0.11% more time.

| Median time | Before | After | Change |
| --- | ---: | ---: | ---: |
| game_packed | 0.663 ms | 0.587 ms | −11.46% |
| grit_mandelbrot | 2.913 ms | 2.927 ms | +0.48% |
| Sum of 94 medians | 774.304 ms | 775.105 ms | +0.10% |

A separate local reduction summed `a[i]*b[i] + a[i]*a[i] + b[i]*b[i]`
over 8,192 doubles for 512 passes. ARM64 and x86-64 emitted SIMD
multiplies and adds for the terms. The ordered accumulation remained
serial. This case regressed on macOS ARM64 from 2.440 to 2.540 ms
(+4.10% over nine pairs). Operation count alone is an imperfect guide
to whether batching pays off.

## Wrapping packed-array indices (2026-12-19)

The release compiler recognises unit-stride loops starting with
`var j := i % array.size()` when all packed accesses use that same
unchanged local index. It checks the full period once and splits the
loop at each wrap. Negative starts, empty arrays, short companion arrays
and shared storage retain the checked loop.

An independent PackedFloat32Array increment emitted SIMD additions on
ARM64 and x86-64. In `game_packed` the ordered floating-point sum stayed
scalar on ARM64. The inner loop still benefited from removing the
repeated remainder and bounds checks.

Nine alternating macOS ARM64 release pairs against 8647a4a matched all
94 results. Only `game_packed` changed in generated C++. It ran faster
in every pair. The other 93 medians summed to 0.36% more time, outweighing
the local saving in the suite total.

| Median time | Before | After | Change |
| --- | ---: | ---: | ---: |
| game_packed | 2.100 ms | 0.665 ms | −68.33% |
| grit_mandelbrot | 2.929 ms | 2.924 ms | −0.17% |
| Sum of 94 medians | 773.257 ms | 774.623 ms | +0.18% |

## Packed vectors and direct iteration (2026-12-19)

Nine alternating macOS ARM64 release pairs compared the compiler with
cae0fe4 using `tools/bench.py --ab`. All 94 results matched. Generated C++
changed in two benchmarks. Both ran faster in every pair.

| Median time | Before | After | Change |
| --- | ---: | ---: | ---: |
| game_untyped_packed_loops | 11.287 ms | 8.899 ms | −21.16% |
| game_typed_loops | 2.645 ms | 2.302 ms | −12.97% |
| game_packed | 2.103 ms | 2.111 ms | +0.38% |
| grit_mandelbrot | 2.948 ms | 2.934 ms | −0.47% |
| Sum of 94 medians | 781.696 ms | 773.712 ms | −1.02% |

The two changed functions saved 2.731 ms combined. The remaining 92
also moved by −0.68% in aggregate, so the full suite change includes
variation unrelated to this optimisation. The wrapping index in
`game_packed` keeps it on the checked path.

A separate local release probe (nine pairs, 512 passes over 4,096
elements) added a constant vector to every position and summed the final
positions, or counted integers above 50 by direct iteration. Median times
fell from 2.716 to 0.250 ms for Vector2, 2.874 to 0.507 ms for Vector3
and 3.172 to 0.237 ms for PackedInt32Array. These isolate hot loops.
Whole-frame savings depend on their share of CPU time.

## Contiguous packed-array loops (2026-12-19)

Nine alternating pairs of macOS ARM64 release builds compared the packed
range emitter with 0f5e287 using `tools/bench.py --ab`. All 94 results
matched. Only the first three functions below changed in the generated C++.

| Median time | Before | After | Change |
| --- | ---: | ---: | ---: |
| `game_untyped_counts` | 1.338 ms | 0.140 ms | −89.54% |
| `game_sieve` | 24.633 ms | 22.157 ms | −10.05% |
| `game_untyped_filter` | 4.359 ms | 4.352 ms | −0.16% |
| Sum of the remaining 91 medians | 746.042 ms | 749.310 ms | +0.44% |
| Sum of all 94 medians | 776.372 ms | 775.959 ms | −0.05% |

The packed integer update and the sieve's byte count beat every baseline
sample in all nine runs. The filter has a serial dependency and showed
little change. Timing shifts elsewhere, including +1.74% for
`game_sieve_untyped`, offset most of the gains in the suite total.
There is no clear suite-wide speedup.

The release emitter checks private storage and the entire index range once
before a contiguous loop. Shared storage, negative indices and out-of-bounds
spans take the original checked path. The native compiler selects vector
width and unrolling. The integer update and byte count used SIMD in both
macOS ARM64 and Linux x86-64 assembly. Only macOS ARM64 was timed.

## Independent numeric loops (2026-12-19)

Nine alternating pairs of macOS ARM64 release builds compared the new emitter
with 8762200 using `tools/bench.py --ab`. All 94 benchmark results matched.

| Median time | Before | After | Change |
| --- | ---: | ---: | ---: |
| `grit_mandelbrot` | 9.939 ms | 2.921 ms | −70.61% |
| Sum of the other 93 medians | 782.431 ms | 779.175 ms | −0.42% |
| Sum of all 94 medians | 792.370 ms | 782.096 ms | −1.30% |

Only Mandelbrot's generated function changed. It ran 3.40× faster, with all
nine runs between 2.878 and 2.992 ms versus 9.882 to 10.072 ms before.
The largest slowdown elsewhere was `dynamic_calls` (+4.17%, 1.821 to
1.897 ms). Its generated code was unchanged, so the timings alone do not
establish a regression or a general speedup for the other workloads.

For eligible unit-stride loops, the emitter groups eight independent numeric
iterations and stores each variable contiguously. A four-iteration experiment
with separate records produced scalar arithmetic. The chosen layout produced
ARM64 NEON double-precision pairs and lets independent instructions overlap.
When one iteration stops, the rest finish individually in source order.
Loops whose iterations diverge early can pay the grouping cost for little
benefit. Debug builds and partial groups use the scalar path.

## Numeric locals across assignments and branches (2026-12-19)

A local that changes type keeps its Variant storage. For addition,
subtraction, multiplication and comparisons, GDNC tracks int and float
assignments, including copies of another local. A type survives an
`if` when both paths agree. Loop boundaries discard these facts. The
same native arithmetic can also write a Variant temporary directly
when both operands already have numeric types.

Nine interleaved pairs of macOS arm64 release exports against `e88dc9a`
ran the same 94 benchmarks on both compilers. All results matched.
The new `game_local_branches` measures a scratch variable used first
as an integer index, then as a floating-point cost on either branch.

| Benchmark | Before | After | Time change |
| --- | ---: | ---: | ---: |
| game_local_branches | 2.186 ms | 0.684 ms | −68.7% |
| game_untyped_vectors | 3.778 ms | 3.261 ms | −13.7% |
| game_untyped_values | 5.635 ms | 5.507 ms | −2.3% |
| game_sieve_untyped | 109.603 ms | 110.236 ms | +0.6% |

Those four functions were the only ones whose emitted benchmark C++
changed. The first two were faster in every pair. The sum of medians
for the original 93 fell from 782.430 to 781.878 ms (0.07%), effectively
unchanged. Including the new benchmark it fell from 784.616 to 782.562 ms
(0.26%). The largest measured slowdown was 2.0%, in `dict_iterate` and
`game_untyped_counts`. The Mandelbrot code was byte-identical.

## Reused loop variables (2026-12-19)

Godot can give successive loop variables the same stack slot. When
the headers are its only writes and the element types are known from
ranges, packed arrays or Strings, GDNC now tracks the distinct types
separately. In `game_untyped_packed_loops`, this lets the compiler add
samples as doubles and compare IDs as integers even though the same
slot later holds Strings.

Nine interleaved pairs of macOS arm64 release exports against `29c5490`
gave matching results on all 93 benchmarks. The packed loop median fell
from 19.092 to 11.355 ms (40.5% less time). The sum of medians fell
from 792.397 to 788.005 ms (0.55%). The other 92 had unchanged emitted
C++ and took 0.43% longer in aggregate. No individual slowdown reached
3%. This comparison excludes unrelated working tree changes.

## Inferring packed array and String loops (2026-12-19)

GDNC can use typed iteration when an untyped local starts as an empty
packed array and the script only appends to it and loops over it. The
array type determines what each read returns, even when `append` converts
an argument. A local holding a String literal used only for iteration
also takes the typed path. Reassignment or escape rules out this inference.

Two macOS arm64 release comparisons with `bench.py --ab` alternated the
original and updated compilers' exports for five pairs and seven pairs.
All 93 benchmark results matched. Pooling the 12 runs per build,
`game_untyped_packed_loops` fell from 33.46 to 19.39 ms (42.0% less time).
Packed arrays alone had brought it to 20.10 ms in an earlier comparison.
The sum of the 93 median times fell from 823.61 to 809.70 ms (1.7%).
Excluding that one benchmark, the sum rose by 0.02%.

Only `game_untyped_packed_loops` changed in the emitted benchmark C++.
The largest pooled slowdown, `game_untyped_counts`, was 1.376 to 1.415 ms
(2.8% longer, 9.0% in the first batch and 0.4% in the second).
`game_scripted_props` took 4.7% less time. These shifts in unchanged
functions may depend on code placement.

## Native calls, member reads and buffer ownership (2026-12-19)

Each row compares two compiled Godot 4.8 stable macOS arm64 release exports.
The second includes the change in that row on top of the earlier changes.
These are medians of settled calls in interleaved runs of selected benchmarks,
using the timing and export code from `tools/bench.py`. Each comparison used
seven runs per build, except the cross-script repeat, which used thirteen
and reversed the order on alternate pairs. The returned values matched
throughout. Each benchmark isolates a particular pattern, so a percentage
here does not predict the speed-up of an entire game.

| Change | Benchmark | Before (µs) | After (µs) | Time saved |
| --- | --- | ---: | ---: | ---: |
| Expose small integer functions to the caller's C++ compiler | cross_script_calls | 4,132 | 2,785 | 32.6% |
| Select the native entry point per override | mixed_overrides | 3,777 | 2,841 | 24.8% |
| Prove a helper cannot run other code and reuse the member lookup across it | member_leaf | 1,212 | 640 | 47.2% |
| Borrow packed arrays for read-only parameters | packed_argument | 4,125 | 620 | 85.0% |
| Check for the enclosing class before looking up a dynamic call by name | dynamic_calls | 2,795 | 1,922 | 31.2% |
| Inline the cached method bind check for properties on self | grit_self_properties | 18,039 | 16,491 | 8.6% |
| Move owned buffers into coroutine frames | coroutine_buffer | 5,036 | 3,766 | 25.2% |

The C++ compiler decides whether to inline. The header definitions are
limited to short integer functions that need no other script-local definitions.
Debug builds and releases with Always Track Call Stacks keep their ordinary
function bodies. The coroutine benchmark measures calls that return immediately.
The signal connection and suspension machinery is unchanged.

Nine pairs of the complete benchmark project built with the compiler from
`5f21ad4` and with all changes, running the other build first on alternate
pairs, gave a geometric mean speed-up of 1.043× across 92 measurable cases.
Excluding the five new benchmarks gave 1.004× across the remaining 87.
The result of every call matched. Three pairs against the interpreter
gave 5.40× overall, with every benchmark faster compiled.

Three median times rose by more than 2.5% in the full A/B run.
`game_match` rose 2.7%, `game_untyped_int_utilities` 4.5% and
`game_typed_checks` 5.0%. The latter two were slower in all nine pairs.
The ARM64 object files showed the same instructions for all three native
functions after normalising addresses, with different offsets within a
64-byte line. This is consistent with the code placement sensitivity
[seen in earlier runs](benchmarks-history.md#coroutine-fixes-bridge-speed-ups-and-code-placement-2026-12-09-to-2026-12-10).

A second comparison used the original benchmark project from `5f21ad4`,
without the five new tests. In seven interleaved pairs the same cases
changed by +0.0%, −1.3% and +0.2% respectively. No median rose by more
than 2.5%. Across the 87 measurable cases the geometric mean speed-up
was 1.009×. Dynamic calls took 34.0% less time and self properties 8.2%
less. Both improved in every pair.

## Code placement (2026-12-19)

Identical machine code at another address runs at another speed on the M4,
so a single A/B of two builds cannot say whether a change or its placement
moved a benchmark. `tools/layout_bench.py` (not a check) times two
toolchains in alternating pairs at the production layout and at four
others, made by padding compiled ahead of each generated source's
functions; nothing GDNC ships changes.

An A/A calibration (one app against itself, 31 pairs, 31 calls per case)
read the three cases that had moved in earlier A/Bs within ±1 %, with
95 % intervals inside ±2 %. Two exports of the same sources had identical
code. Moving the same code then changed settled times by −8.5 % to
+27.6 % (15 pairs per layout): dynamic_calls +27.6 % at one layout,
game_packed_temporaries −8 % at three, game_typed_checks and
game_untyped_int_utilities up to −3.9 %. A whole 64-byte shift, with every
function at its old offset in its cache line, still moved game_match
+3.7 %. A CPU profile reproduced the dynamic_calls difference: most of the
extra cycles land on one load just after the call into the engine, with
the same instructions and loop size in both layouts. That points to
prediction indexed by address, not to where loops start.

Aligning every loop and every function with loops to 32 bytes (macOS
arm64 only) was measured against the same compiler without it at all five
layouts (13 pairs): the geometric mean moved +0.12 %, game_typed_paths and
game_typed_checks took about 3 % longer, and the spread across layouts did
not narrow. It was not adopted. The compiler has no other control over
placement short of fixing every function's address, which the next change
to any script would undo. A change under about 3 % on one of these cases
needs `layout_bench.py` across layouts before it counts as a gain or a
loss.

## Latest figures before the work of 2026-12-20

The figures measured after the work of 2026-12-19, before the work below.

Machine: Apple M4 (macOS). Godot 4.8.stable, measured 2026-12-19 23:48 GMT.

<!-- release results -->

| Benchmark | Interpreted | Compiled | Speed-up |
| --- | ---: | ---: | ---: |
| typed_int | 63.3 ms | 4.0 ms | 15.65× |
| typed_float | 42.2 ms | 4.9 ms | 8.56× |
| untyped_logic | 79.3 ms | 20.5 ms | 3.86× |
| vector_math | 17.6 ms | 8.4 ms | 2.11× |
| node_properties | 15.9 ms | 8.6 ms | 1.84× |
| engine_calls | 9.2 ms | 6.5 ms | 1.41× |
| typed_builtin | 9.0 ms | 2.6 ms | 3.44× |
| indexing | 30.9 ms | 1.9 ms | 16.07× |
| dynamic_calls | 14.3 ms | 2.0 ms | 7.18× |
| signal_dispatch | 35.0 ms | 16.3 ms | 2.15× |
| typed_calls | 45.1 ms | 2.7 ms | 16.45× |
| cross_script_calls | 43.1 ms | 2.7 ms | 15.77× |
| mixed_overrides | 32.9 ms | 2.8 ms | 11.79× |
| member_leaf | 36.6 ms | 0.6 ms | 58.18× |
| packed_argument | 23.3 ms | 0.6 ms | 37.51× |
| coroutine_buffer | 15.2 ms | 3.7 ms | 4.10× |
| game_members | 8.6 ms | 0.5 ms | 16.23× |
| game_copies | 4.4 ms | 1.4 ms | 3.16× |
| game_typed_arrays | 20.5 ms | 0.3 ms | 59.63× |
| game_typed_paths | 7.2 ms | 1.6 ms | 4.39× |
| game_object_calls | 31.7 ms | 2.7 ms | 11.55× |
| game_conversions | 25.1 ms | 7.2 ms | 3.48× |
| game_loops | 24.8 ms | 6.0 ms | 4.11× |
| game_match | 55.8 ms | 2.0 ms | 28.10× |
| game_values | 22.3 ms | 5.2 ms | 4.29× |
| game_helpers | 130.7 ms | 12.9 ms | 10.16× |
| game_untyped_members | 27.0 ms | 5.5 ms | 4.87× |
| game_strings | 26.1 ms | 12.7 ms | 2.06× |
| game_grid | 19.7 ms | 0.4 ms | 52.43× |
| game_packed | 20.4 ms | 0.6 ms | 34.99× |
| game_names | 26.7 ms | 8.5 ms | 3.12× |
| game_text_arguments | 45.1 ms | 5.8 ms | 7.75× |
| game_vectors | 11.9 ms | 1.1 ms | 10.77× |
| game_shape_methods | 17.6 ms | 1.3 ms | 13.35× |
| game_ui | 10.0 ms | 6.0 ms | 1.67× |
| game_validity | 59.3 ms | 16.4 ms | 3.62× |
| game_object_compare | 32.0 ms | 9.0 ms | 3.56× |
| game_hierarchy | 37.0 ms | 7.8 ms | 4.74× |
| dict_string_keys | 13.7 ms | 4.8 ms | 2.87× |
| dict_name_keys | 7.4 ms | 2.5 ms | 2.92× |
| dict_typed | 12.7 ms | 4.6 ms | 2.76× |
| dict_iterate | 6.7 ms | 2.6 ms | 2.60× |
| dict_get_default | 46.6 ms | 12.3 ms | 3.79× |
| untyped_containers | 36.1 ms | 10.9 ms | 3.30× |
| script_engine_props | 18.6 ms | 8.6 ms | 2.17× |
| engine_object_calls | 10.8 ms | 4.2 ms | 2.59× |
| game_autoloads | 14.4 ms | 3.7 ms | 3.92× |
| game_spawn | 12.5 ms | 2.9 ms | 4.28× |
| game_typed_literals | 18.3 ms | 6.8 ms | 2.72× |
| game_typed_loops | 11.0 ms | 2.2 ms | 4.95× |
| game_utilities | 28.3 ms | 4.0 ms | 7.13× |
| game_callables | 9.3 ms | 4.1 ms | 2.29× |
| game_casts | 9.6 ms | 4.4 ms | 2.17× |
| game_coroutines | 14.4 ms | 2.9 ms | 4.96× |
| game_duplicate | 9.9 ms | 8.4 ms | 1.18× |
| game_lambdas | 14.1 ms | 7.4 ms | 1.91× |
| game_self_lambdas | 10.6 ms | 4.6 ms | 2.29× |
| game_variant_utilities | 20.4 ms | 2.6 ms | 7.74× |
| engine_variant_args | 14.8 ms | 9.1 ms | 1.62× |
| game_await | 9.4 ms | 8.3 ms | 1.13× |
| game_self_args | 10.5 ms | 2.6 ms | 4.00× |
| game_member_lines | 18.4 ms | 1.7 ms | 10.73× |
| game_untyped_values | 25.1 ms | 4.9 ms | 5.16× |
| game_setters | 15.5 ms | 2.3 ms | 6.79× |
| game_instances | 20.9 ms | 11.8 ms | 1.78× |
| game_script_values | 12.8 ms | 4.7 ms | 2.75× |
| engine_defaults | 12.4 ms | 9.6 ms | 1.30× |
| engine_heap_results | 52.5 ms | 29.8 ms | 1.76× |
| game_folded_constants | 108.5 ms | 2.7 ms | 40.28× |
| game_folded_divisors | 43.8 ms | 2.0 ms | 21.92× |
| game_packed_temporaries | 10.5 ms | 2.4 ms | 4.32× |
| game_typed_checks | 9.9 ms | 1.9 ms | 5.34× |
| game_scripted_props | 33.2 ms | 15.5 ms | 2.14× |
| game_sieve | 728.4 ms | 21.9 ms | 33.26× |
| game_sieve_untyped | 1133.8 ms | 110.4 ms | 10.27× |
| game_sieve_array | 914.3 ms | 49.7 ms | 18.41× |
| untyped_len | 45.0 ms | 14.0 ms | 3.22× |
| game_untyped_filter | 60.9 ms | 4.3 ms | 14.01× |
| game_untyped_counts | 35.4 ms | 0.1 ms | 254.92× |
| game_local_branches | 7.4 ms | 0.7 ms | 10.90× |
| game_untyped_clamps | 35.0 ms | 0.7 ms | 49.79× |
| game_untyped_int_utilities | 18.5 ms | 2.3 ms | 8.18× |
| game_untyped_vectors | 20.2 ms | 3.2 ms | 6.27× |
| game_untyped_packed_loops | 51.6 ms | 8.6 ms | 6.00× |
| grit_sum_to | 101.8 ms | < 0.1 ms | > 1018× |
| grit_collatz_steps | 762.2 ms | 27.0 ms | 28.26× |
| grit_count_primes | 109.5 ms | 4.9 ms | 22.46× |
| grit_mandelbrot | 189.2 ms | 2.8 ms | 67.60× |
| grit_particles | 19.1 ms | 2.5 ms | 7.63× |
| grit_build_text | 11.9 ms | 9.8 ms | 1.21× |
| grit_count_keys | 48.3 ms | 12.8 ms | 3.76× |
| grit_spawn_nodes | 14.5 ms | 12.8 ms | 1.13× |
| grit_node_properties | 44.5 ms | 23.0 ms | 1.93× |
| grit_self_properties | 29.8 ms | 16.3 ms | 1.82× |
