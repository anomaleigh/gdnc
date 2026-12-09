# Benchmarks

How much faster a GDNC-compiled game runs than the same game interpreted,
measured on what players run: release exports (requirements.md §6.6).

## Latest: release exports

Written by `python3 tools/bench.py --runs 9 --write docs/benchmarks.md`.

By category (§6.6):

- **Typed maths** (typed_int, typed_float, typed_calls, vector_math,
  indexing, typed_builtin): 2.1–17× faster than the interpreter.
- **Untyped logic** (untyped_logic, dynamic_calls, untyped_containers):
  3.4–4.7× faster. In release builds a call by name on an object with a
  compiled script calls its method directly (dynamic_calls).
- **Signals into script methods** (signal_dispatch): 2.1× faster.
- **Engine-heavy code** (node_properties, engine_calls): 1.2–1.7× faster.
  Engine properties are read and written through their getters and
  setters directly where that is exactly what the lookup by name would do
  (no `_get`/`_set` on the object's script), and release builds call
  engine methods without re-validating the object, as the interpreter's
  release build does. Most of the remaining time is in the engine itself.
  Engine properties of an object whose own script is compiled
  (script_engine_props) are 1.3× faster: the lookup by name has to go
  through the script first, as the interpreter's does.
- **Game-shaped code** (the `game_*` benchmarks: script-typed members and
  calls, copies, typed arrays, conversions, loops, `match`, values built
  from components, helper functions, members by name, Strings, grid
  maths, packed arrays, names compared, 3D maths, user-interface text,
  objects checked for validity, methods through a class hierarchy, a
  packed array kept from a function's result, a typed Array of a script
  class taken from an untyped value): 1.12–52× faster. The least gain is
  where most of the time is the engine's own work: a typed Array taken
  from an untyped value (game_typed_checks, 1.12×), where each assignment
  asks the engine for the Array's element type, user-interface text and
  names passed to and from the engine (game_ui, 1.46×) and Strings copied
  around (game_strings, 2.22×).
- **Dictionaries** (the `dict_*` benchmarks: String, StringName and typed
  keys, iteration): 2.6–2.9× faster. Reads with int, StringName and
  String keys find the entry in the engine's memory, and so do writes to
  a key that is already there; new keys are added by the engine. `get()`
  with a default that is a new Array or Dictionary (dict_get_default) is
  3.6× faster: the default is only built when the key is missing.
- **Common patterns** (engine methods returning objects, autoloads, a
  scripted scene instantiated, typed literals, typed loops, utility
  functions, a lambda called, casts, coroutines, a node duplicated):
  1.15–7.6× faster. The least gain is a scripted node duplicated
  (game_duplicate, 1.15×), mostly the engine's own copying, and typed
  literals built in a loop (game_typed_literals, 1.51×), mostly the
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
  math functions and `**` of constants): 22–41× faster. Their value can
  depend on the machine, so compiled code computes them once on the
  device, as the interpreter does when it loads the script.
- **Grit's benchmarks** (the `grit_*` benchmarks, ported unchanged from
  [Grit](https://github.com/DasDarki/grit) with its inputs): 1.03–30×
  faster; `grit_sum_to` is reduced to a formula by the C++ compiler. See
  [the history](benchmarks-history.md#grits-benchmarks-and-what-they-led-to-2026-11-30)
  for a comparison with Grit's published times.
- **Real projects** (`tools/real_projects_check.py`, release exports):
  battle-board's seeded computer-against-computer matches run 5.68× faster
  compiled (the board AI 5.66×, the fight AI 6.21×, the fight simulation
  6.68×). monsters' measure, the slowest frame of each second, is noisy;
  compiled is ahead (1.56×). Most of monsters' frame is the engine's own
  work: its physics step takes the same time in both builds (0.8 ms), and
  of the samples where the host's main thread was busy during a match
  (tools/profiler.py), about half had no script on the stack, a third
  were engine methods that scripts called, and one in seven was compiled
  GDScript itself.

Machine: Apple M4 (macOS). Godot 4.8.rc3, measured 2026-12-09 04:13 GMT.

<!-- release results -->

| Benchmark | Interpreted | Compiled | Speed-up |
| --- | ---: | ---: | ---: |
| typed_int | 61.9 ms | 3.7 ms | 16.85× |
| typed_float | 41.6 ms | 4.9 ms | 8.56× |
| untyped_logic | 80.0 ms | 21.2 ms | 3.77× |
| vector_math | 17.5 ms | 8.3 ms | 2.11× |
| node_properties | 15.2 ms | 9.2 ms | 1.66× |
| engine_calls | 9.3 ms | 7.5 ms | 1.24× |
| typed_builtin | 8.3 ms | 2.5 ms | 3.27× |
| indexing | 28.9 ms | 4.5 ms | 6.39× |
| dynamic_calls | 13.4 ms | 2.8 ms | 4.73× |
| signal_dispatch | 35.8 ms | 16.7 ms | 2.14× |
| typed_calls | 42.2 ms | 2.6 ms | 16.02× |
| game_members | 8.7 ms | 0.5 ms | 16.70× |
| game_copies | 4.6 ms | 1.5 ms | 3.14× |
| game_typed_arrays | 19.6 ms | 2.7 ms | 7.15× |
| game_object_calls | 32.2 ms | 2.8 ms | 11.48× |
| game_conversions | 25.6 ms | 6.8 ms | 3.77× |
| game_loops | 23.6 ms | 5.8 ms | 4.07× |
| game_match | 55.3 ms | 2.6 ms | 21.13× |
| game_values | 22.8 ms | 5.1 ms | 4.51× |
| game_helpers | 129.1 ms | 12.6 ms | 10.27× |
| game_untyped_members | 26.9 ms | 9.2 ms | 2.91× |
| game_strings | 26.2 ms | 11.8 ms | 2.22× |
| game_grid | 19.5 ms | 0.4 ms | 51.94× |
| game_packed | 20.5 ms | 2.1 ms | 9.84× |
| game_names | 27.0 ms | 8.5 ms | 3.19× |
| game_vectors | 12.0 ms | 1.6 ms | 7.52× |
| game_ui | 9.9 ms | 6.8 ms | 1.46× |
| game_validity | 59.7 ms | 24.0 ms | 2.49× |
| game_hierarchy | 36.7 ms | 7.5 ms | 4.88× |
| dict_string_keys | 13.5 ms | 4.7 ms | 2.88× |
| dict_name_keys | 7.3 ms | 2.5 ms | 2.87× |
| dict_typed | 12.7 ms | 4.5 ms | 2.79× |
| dict_iterate | 6.8 ms | 2.6 ms | 2.63× |
| dict_get_default | 46.6 ms | 12.8 ms | 3.64× |
| untyped_containers | 36.2 ms | 10.6 ms | 3.40× |
| script_engine_props | 18.9 ms | 15.0 ms | 1.26× |
| engine_object_calls | 10.6 ms | 5.6 ms | 1.91× |
| game_autoloads | 14.4 ms | 3.5 ms | 4.07× |
| game_spawn | 12.9 ms | 3.1 ms | 4.20× |
| game_typed_literals | 18.9 ms | 12.5 ms | 1.51× |
| game_typed_loops | 11.0 ms | 2.7 ms | 4.13× |
| game_utilities | 28.0 ms | 3.7 ms | 7.60× |
| game_callables | 9.4 ms | 4.9 ms | 1.92× |
| game_casts | 9.6 ms | 4.5 ms | 2.13× |
| game_coroutines | 14.1 ms | 2.8 ms | 5.00× |
| game_duplicate | 9.8 ms | 8.5 ms | 1.15× |
| game_lambdas | 14.3 ms | 7.7 ms | 1.86× |
| game_self_lambdas | 10.5 ms | 4.6 ms | 2.30× |
| game_variant_utilities | 20.3 ms | 7.4 ms | 2.74× |
| engine_variant_args | 14.8 ms | 9.5 ms | 1.55× |
| game_await | 9.4 ms | 9.1 ms | 1.04× |
| game_self_args | 10.6 ms | 2.8 ms | 3.85× |
| game_member_lines | 18.6 ms | 1.7 ms | 10.99× |
| game_untyped_values | 25.2 ms | 6.4 ms | 3.91× |
| game_setters | 15.3 ms | 2.2 ms | 6.81× |
| game_instances | 20.9 ms | 11.9 ms | 1.75× |
| game_script_values | 12.8 ms | 5.6 ms | 2.29× |
| engine_defaults | 12.3 ms | 9.6 ms | 1.28× |
| game_folded_constants | 109.7 ms | 2.7 ms | 40.59× |
| game_folded_divisors | 44.2 ms | 2.0 ms | 22.34× |
| game_packed_temporaries | 10.3 ms | 2.3 ms | 4.59× |
| game_typed_checks | 10.1 ms | 9.0 ms | 1.12× |
| grit_sum_to | 100.1 ms | < 0.1 ms | > 1001× |
| grit_collatz_steps | 766.4 ms | 25.8 ms | 29.73× |
| grit_count_primes | 110.4 ms | 4.8 ms | 23.16× |
| grit_mandelbrot | 189.4 ms | 8.9 ms | 21.21× |
| grit_particles | 18.7 ms | 2.9 ms | 6.47× |
| grit_build_text | 13.1 ms | 10.6 ms | 1.23× |
| grit_count_keys | 48.1 ms | 13.1 ms | 3.68× |
| grit_spawn_nodes | 15.3 ms | 14.9 ms | 1.03× |
| grit_node_properties | 44.5 ms | 23.8 ms | 1.87× |
| grit_self_properties | 30.3 ms | 18.1 ms | 1.68× |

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

Since this table, the coroutine fixes of 2026-12-09 (a script's reload
cancels its waiting coroutines; an `await` is safe from a signal emitted
on another thread; `_signal_callback` called by hand behaves as
interpreted) made game_coroutines about 3 % slower and left game_await
within 1 % (nine interleaved runs of the compiler and runtime from before
and after). A coroutine's frame now carries what a waiting coroutine needs
for those fixes, and sets it on every call, even one that never waits.
Leaving it unset until the first wait was faster but unsafe, so the 3 % is
accepted as the cost of the fixes.

The later thread-safety fixes to coroutines left game_coroutines and
game_await unchanged (fifteen interleaved runs), but made
game_self_lambdas about 9 % slower and game_names, dynamic_calls and
typed_builtin 3 to 4 %. That is code placement, not the fixes: only the
coroutine code grew, and every function after it in the library moved 92
bytes with identical machine code, which put game_self_lambdas' loop 4
bytes before a 64-byte boundary. Padding the coroutine code would move it
back until the next change moves it again; the remedies tried before
(64-byte alignment, a shuffled-layout A/B) are in
[benchmarks-history.md](benchmarks-history.md).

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

## Latest figures before the output review and Godot 4.8 rc3 (2026-12-08)

The table that stood at the top of this file before the work below (nine
runs each, same machine). game_vectors has since gained Color methods, so
its row measures less work than today's. Real projects then: battle-board
5.62× (board AI 5.60×, fight AI 6.25×, fight simulation 6.65×), monsters
1.66×.

Release exports on Godot 4.8 rc2, measured 2026-12-08 15:31 GMT:

| Benchmark | Interpreted | Compiled | Speed-up |
| --- | ---: | ---: | ---: |
| typed_int | 64.5 ms | 3.7 ms | 17.54× |
| typed_float | 44.3 ms | 4.9 ms | 9.10× |
| untyped_logic | 79.9 ms | 20.5 ms | 3.91× |
| vector_math | 18.0 ms | 7.9 ms | 2.29× |
| node_properties | 15.6 ms | 9.5 ms | 1.65× |
| engine_calls | 9.6 ms | 8.0 ms | 1.20× |
| typed_builtin | 8.8 ms | 2.6 ms | 3.37× |
| indexing | 30.0 ms | 4.7 ms | 6.41× |
| dynamic_calls | 13.7 ms | 2.8 ms | 4.82× |
| signal_dispatch | 35.8 ms | 16.3 ms | 2.19× |
| typed_calls | 42.8 ms | 2.5 ms | 17.00× |
| game_members | 8.6 ms | 0.5 ms | 17.16× |
| game_copies | 4.5 ms | 1.5 ms | 2.94× |
| game_typed_arrays | 19.8 ms | 2.7 ms | 7.24× |
| game_object_calls | 32.4 ms | 2.8 ms | 11.58× |
| game_conversions | 25.6 ms | 6.7 ms | 3.80× |
| game_loops | 24.5 ms | 5.8 ms | 4.19× |
| game_match | 55.5 ms | 2.6 ms | 21.55× |
| game_values | 22.7 ms | 5.0 ms | 4.57× |
| game_helpers | 128.2 ms | 12.7 ms | 10.13× |
| game_untyped_members | 26.9 ms | 9.3 ms | 2.90× |
| game_strings | 26.3 ms | 11.8 ms | 2.23× |
| game_grid | 19.7 ms | 0.7 ms | 26.90× |
| game_packed | 20.6 ms | 2.1 ms | 9.78× |
| game_names | 26.3 ms | 8.5 ms | 3.11× |
| game_vectors | 9.6 ms | 1.6 ms | 6.05× |
| game_ui | 10.0 ms | 6.8 ms | 1.47× |
| game_validity | 59.1 ms | 23.8 ms | 2.48× |
| game_hierarchy | 36.6 ms | 7.4 ms | 4.97× |
| dict_string_keys | 13.6 ms | 4.7 ms | 2.90× |
| dict_name_keys | 7.4 ms | 2.5 ms | 2.96× |
| dict_typed | 12.8 ms | 4.5 ms | 2.85× |
| dict_iterate | 6.8 ms | 2.6 ms | 2.63× |
| dict_get_default | 46.3 ms | 12.2 ms | 3.79× |
| untyped_containers | 36.1 ms | 10.5 ms | 3.43× |
| script_engine_props | 19.2 ms | 15.2 ms | 1.27× |
| engine_object_calls | 10.8 ms | 5.5 ms | 1.95× |
| game_autoloads | 14.7 ms | 3.5 ms | 4.17× |
| game_spawn | 12.3 ms | 3.0 ms | 4.06× |
| game_typed_literals | 18.8 ms | 12.4 ms | 1.52× |
| game_typed_loops | 11.0 ms | 2.6 ms | 4.19× |
| game_utilities | 27.7 ms | 3.7 ms | 7.49× |
| game_callables | 9.5 ms | 4.7 ms | 2.03× |
| game_casts | 9.6 ms | 4.4 ms | 2.20× |
| game_coroutines | 13.8 ms | 5.4 ms | 2.56× |
| game_duplicate | 9.7 ms | 8.3 ms | 1.18× |
| game_lambdas | 14.4 ms | 7.4 ms | 1.93× |
| game_self_lambdas | 10.5 ms | 4.6 ms | 2.27× |
| game_variant_utilities | 20.4 ms | 7.3 ms | 2.80× |
| engine_variant_args | 14.8 ms | 9.4 ms | 1.57× |
| game_await | 9.3 ms | 8.8 ms | 1.07× |
| game_self_args | 10.2 ms | 2.7 ms | 3.79× |
| game_member_lines | 18.6 ms | 1.7 ms | 10.77× |
| game_untyped_values | 25.0 ms | 6.6 ms | 3.82× |
| game_setters | 15.3 ms | 2.3 ms | 6.68× |
| game_instances | 20.9 ms | 12.2 ms | 1.71× |
| game_script_values | 13.0 ms | 5.5 ms | 2.35× |
| engine_defaults | 12.1 ms | 9.4 ms | 1.28× |
| game_folded_constants | 113.3 ms | 2.7 ms | 42.71× |
| game_folded_divisors | 45.6 ms | 1.9 ms | 23.93× |
| game_packed_temporaries | 10.4 ms | 2.2 ms | 4.64× |
| game_typed_checks | 10.2 ms | 8.6 ms | 1.19× |
| grit_sum_to | 110.1 ms | < 0.1 ms | > 1101× |
| grit_collatz_steps | 772.5 ms | 25.1 ms | 30.74× |
| grit_count_primes | 110.7 ms | 4.5 ms | 24.43× |
| grit_mandelbrot | 187.9 ms | 8.9 ms | 21.06× |
| grit_particles | 19.4 ms | 2.9 ms | 6.75× |
| grit_build_text | 12.7 ms | 10.0 ms | 1.28× |
| grit_count_keys | 48.6 ms | 12.9 ms | 3.76× |
| grit_spawn_nodes | 15.3 ms | 14.9 ms | 1.03× |
| grit_node_properties | 44.9 ms | 24.2 ms | 1.86× |
| grit_self_properties | 31.3 ms | 20.4 ms | 1.54× |

## The output review and Godot 4.8 rc3 (2026-12-09)

A review of the generated C++ and the runtime it calls:

- Constants of value types (Vector2, Color, Rect2 and the like) are C++
  values, not Variants read on each use (game_grid).
- A function that uses `await` runs on the stack until it first
  suspends, and `await` of a value that is not a signal or object costs
  no call (game_coroutines).
- An engine object is made directly into its variable (game_instances).
- Color's lerp(), darkened(), lightened(), blend(), inverted(),
  get_luminance() and is_equal_approx() are computed inline, as Vector
  methods already were; game_vectors now calls them. Color.clamp() stays
  an engine call: 32-bit ARM rounds it differently.

An interleaved A/B of the compiler and runtime from before and after (nine
runs each, both on Godot 4.8 rc3) found every benchmark within 3 %, except
game_vectors −58.6 %, game_coroutines −48.5 %, game_grid −47.8 %,
game_validity −8.1 %, game_copies −5.7 %, grit_self_properties −5.4 %,
game_callables −5.0 %, game_spawn −4.3 %, game_instances −3.9 %,
game_casts +5.1 % and untyped_logic +3.4 %. untyped_logic's release
machine code is identical in both builds; game_casts' loop is the same
C++, and only the three objects it makes before the loop are made
differently: code placement.

The same GDNC library on Godot's rc2 and rc3 release templates (nine runs
each, `bench.py --template-ab`) found every benchmark within 3 %, except
game_typed_checks +4.6 % and grit_build_text +4.4 % on rc3 (Godot's
build, not GDNC's), and engine properties faster on rc3: grit_self_properties
−7.2 %, engine_calls −5.9 %, script_engine_props −5.4 %,
grit_node_properties −5.4 % and node_properties −4.9 %. battle-board's
matches went from 5.62× to 5.68× faster than interpreted.
