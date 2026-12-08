# Benchmarks

How much faster a GDNC-compiled game runs than the same game interpreted,
measured on what players run: release exports (requirements.md §6.6).

## Latest: release exports

Written by `python3 tools/bench.py --runs 9 --write docs/benchmarks.md`.

By category (§6.6):

- **Typed maths** (typed_int, typed_float, typed_calls, vector_math,
  indexing, typed_builtin): 2.3–18× faster than the interpreter.
- **Untyped logic** (untyped_logic, dynamic_calls, untyped_containers):
  3.4–4.8× faster. In release builds a call by name on an object with a
  compiled script calls its method directly (dynamic_calls).
- **Signals into script methods** (signal_dispatch): 2.2× faster.
- **Engine-heavy code** (node_properties, engine_calls): 1.2–1.7× faster.
  Engine properties are read and written through their getters and
  setters directly where that is exactly what the lookup by name would do
  (no `_get`/`_set` on the object's script), and release builds call
  engine methods without re-validating the object, as the interpreter's
  release build does. Most of the remaining time is in the engine itself.
  Engine properties of an object whose own script is compiled
  (script_engine_props) are 1.2× faster: the lookup by name has to go
  through the script first, as the interpreter's does.
- **Game-shaped code** (the `game_*` benchmarks: script-typed members and
  calls, copies, typed arrays, conversions, loops, `match`, values built
  from components, helper functions, members by name, Strings, grid
  maths, packed arrays, names compared, 3D maths, user-interface text,
  objects checked for validity, methods through a class hierarchy, a
  packed array kept from a function's result): 1.47–27× faster. The least gain is where most of the time is the
  engine's own work: user-interface text and names passed to and from the
  engine (game_ui, 1.47×) and Strings copied around (game_strings, 2.26×).
- **Dictionaries** (the `dict_*` benchmarks: String, StringName and typed
  keys, iteration): 2.6–2.9× faster. Reads with int, StringName and
  String keys find the entry in the engine's memory, and so do writes to
  a key that is already there; new keys are added by the engine. `get()`
  with a default that is a new Array or Dictionary (dict_get_default) is
  3.9× faster: the default is only built when the key is missing.
- **Common patterns** (engine methods returning objects, autoloads, a
  scripted scene instantiated, typed literals, typed loops, utility
  functions, a lambda called, casts, coroutines, a node duplicated):
  1.17–7.6× faster. The least gain is a scripted node duplicated
  (game_duplicate, 1.17×), mostly the engine's own copying, and typed
  literals built in a loop (game_typed_literals, 1.53×), mostly the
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
  math functions and `**` of constants): 24–42× faster. Their value can
  depend on the machine, so compiled code computes them once on the
  device, as the interpreter does when it loads the script.
- **Grit's benchmarks** (the `grit_*` benchmarks, ported unchanged from
  [Grit](https://github.com/DasDarki/grit) with its inputs): 1.03–30×
  faster; `grit_sum_to` is reduced to a formula by the C++ compiler. See
  [the history](benchmarks-history.md#grits-benchmarks-and-what-they-led-to-2026-11-30)
  for a comparison with Grit's published times.
- **Real projects** (`tools/real_projects_check.py`, release exports):
  battle-board's seeded computer-against-computer matches run 5.43× faster
  compiled (the board AI 5.40×, the fight AI 5.98×, the fight simulation
  6.61×). monsters' measure, the slowest frame of each second, is noisy;
  compiled is ahead (1.66×). Most of monsters' frame is the engine's own
  work: its physics step takes the same time in both builds (0.8 ms), and
  of the samples where the host's main thread was busy during a match
  (tools/profiler.py), about half had no script on the stack, a third
  were engine methods that scripts called, and one in seven was compiled
  GDScript itself.

Machine: Apple M4 (macOS). Godot 4.8.rc2, measured 2026-12-08 04:26 GMT.

<!-- release results -->

| Benchmark | Interpreted | Compiled | Speed-up |
| --- | ---: | ---: | ---: |
| typed_int | 65.3 ms | 3.7 ms | 17.81× |
| typed_float | 44.3 ms | 4.9 ms | 9.11× |
| untyped_logic | 80.0 ms | 21.4 ms | 3.74× |
| vector_math | 18.3 ms | 8.2 ms | 2.25× |
| node_properties | 15.9 ms | 9.5 ms | 1.67× |
| engine_calls | 9.6 ms | 8.1 ms | 1.18× |
| typed_builtin | 8.8 ms | 2.6 ms | 3.42× |
| indexing | 30.4 ms | 4.6 ms | 6.65× |
| dynamic_calls | 13.6 ms | 2.8 ms | 4.78× |
| signal_dispatch | 35.8 ms | 16.2 ms | 2.21× |
| typed_calls | 42.7 ms | 2.6 ms | 16.17× |
| game_members | 8.6 ms | 0.5 ms | 16.06× |
| game_copies | 4.5 ms | 1.8 ms | 2.56× |
| game_typed_arrays | 20.0 ms | 2.7 ms | 7.32× |
| game_object_calls | 32.5 ms | 2.8 ms | 11.46× |
| game_conversions | 24.8 ms | 6.8 ms | 3.65× |
| game_loops | 24.3 ms | 5.9 ms | 4.10× |
| game_match | 55.2 ms | 2.6 ms | 20.92× |
| game_values | 22.6 ms | 5.0 ms | 4.49× |
| game_helpers | 128.5 ms | 12.7 ms | 10.09× |
| game_untyped_members | 26.9 ms | 9.3 ms | 2.89× |
| game_strings | 26.2 ms | 11.6 ms | 2.26× |
| game_grid | 19.6 ms | 0.7 ms | 26.97× |
| game_packed | 20.5 ms | 2.1 ms | 9.84× |
| game_names | 26.5 ms | 8.4 ms | 3.16× |
| game_vectors | 9.7 ms | 1.6 ms | 6.13× |
| game_ui | 9.9 ms | 6.8 ms | 1.47× |
| game_validity | 59.7 ms | 26.0 ms | 2.29× |
| game_hierarchy | 37.0 ms | 7.5 ms | 4.91× |
| dict_string_keys | 13.5 ms | 4.7 ms | 2.89× |
| dict_name_keys | 7.4 ms | 2.6 ms | 2.88× |
| dict_typed | 12.7 ms | 4.5 ms | 2.82× |
| dict_iterate | 6.8 ms | 2.6 ms | 2.61× |
| dict_get_default | 47.0 ms | 12.2 ms | 3.85× |
| untyped_containers | 36.4 ms | 10.7 ms | 3.39× |
| script_engine_props | 18.9 ms | 15.3 ms | 1.24× |
| engine_object_calls | 10.7 ms | 5.7 ms | 1.88× |
| game_autoloads | 14.6 ms | 3.5 ms | 4.13× |
| game_spawn | 12.4 ms | 3.2 ms | 3.95× |
| game_typed_literals | 18.8 ms | 12.3 ms | 1.53× |
| game_typed_loops | 11.0 ms | 2.7 ms | 4.10× |
| game_utilities | 28.1 ms | 3.7 ms | 7.59× |
| game_callables | 9.5 ms | 4.8 ms | 1.98× |
| game_casts | 9.4 ms | 4.5 ms | 2.12× |
| game_coroutines | 13.7 ms | 5.6 ms | 2.45× |
| game_duplicate | 10.0 ms | 8.5 ms | 1.17× |
| game_lambdas | 14.5 ms | 7.7 ms | 1.89× |
| game_self_lambdas | 10.5 ms | 4.7 ms | 2.24× |
| game_variant_utilities | 20.5 ms | 7.6 ms | 2.71× |
| engine_variant_args | 14.9 ms | 9.6 ms | 1.55× |
| game_await | 9.5 ms | 8.9 ms | 1.06× |
| game_self_args | 10.5 ms | 2.7 ms | 3.88× |
| game_member_lines | 18.6 ms | 1.7 ms | 10.80× |
| game_untyped_values | 25.1 ms | 6.6 ms | 3.81× |
| game_setters | 15.3 ms | 2.3 ms | 6.69× |
| game_instances | 21.5 ms | 14.1 ms | 1.53× |
| game_script_values | 13.1 ms | 5.7 ms | 2.30× |
| engine_defaults | 12.3 ms | 9.6 ms | 1.28× |
| game_folded_constants | 113.3 ms | 2.7 ms | 42.15× |
| game_folded_divisors | 46.5 ms | 2.0 ms | 23.54× |
| game_packed_temporaries | 10.5 ms | 2.2 ms | 4.76× |
| grit_sum_to | 105.4 ms | < 0.1 ms | > 1054× |
| grit_collatz_steps | 770.4 ms | 25.3 ms | 30.43× |
| grit_count_primes | 109.8 ms | 4.7 ms | 23.44× |
| grit_mandelbrot | 190.3 ms | 8.9 ms | 21.30× |
| grit_particles | 19.3 ms | 2.9 ms | 6.65× |
| grit_build_text | 13.3 ms | 10.4 ms | 1.28× |
| grit_count_keys | 49.5 ms | 13.1 ms | 3.78× |
| grit_spawn_nodes | 15.3 ms | 14.9 ms | 1.03× |
| grit_node_properties | 46.1 ms | 24.1 ms | 1.91× |
| grit_self_properties | 31.5 ms | 20.2 ms | 1.55× |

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

## Latest figures before the 1.0.0-rc2.4 checks (2026-12-06)

The table that stood at the top of this file before the work below (nine
runs each, same machine; game_folded_constants, game_folded_divisors and
game_packed_temporaries were added during that work). Real projects then:
battle-board 5.47× (board AI 5.44×, fight AI 6.00×, fight simulation
6.64×), monsters 1.61×.

Release exports on Godot 4.8 rc2, measured 2026-12-06 16:14 GMT:

| Benchmark | Interpreted | Compiled | Speed-up |
| --- | ---: | ---: | ---: |
| typed_int | 64.1 ms | 3.7 ms | 17.49× |
| typed_float | 44.4 ms | 4.9 ms | 9.13× |
| untyped_logic | 80.1 ms | 20.5 ms | 3.90× |
| vector_math | 18.1 ms | 8.2 ms | 2.20× |
| node_properties | 15.9 ms | 9.7 ms | 1.64× |
| engine_calls | 9.5 ms | 7.9 ms | 1.20× |
| typed_builtin | 8.7 ms | 2.6 ms | 3.34× |
| indexing | 30.3 ms | 4.6 ms | 6.62× |
| dynamic_calls | 13.8 ms | 2.8 ms | 4.87× |
| signal_dispatch | 35.7 ms | 16.4 ms | 2.17× |
| typed_calls | 42.9 ms | 2.7 ms | 16.09× |
| game_members | 8.6 ms | 0.5 ms | 16.46× |
| game_copies | 4.6 ms | 1.7 ms | 2.63× |
| game_typed_arrays | 20.1 ms | 2.7 ms | 7.38× |
| game_object_calls | 32.3 ms | 2.8 ms | 11.39× |
| game_conversions | 24.4 ms | 6.8 ms | 3.57× |
| game_loops | 24.2 ms | 6.0 ms | 4.06× |
| game_match | 55.4 ms | 2.6 ms | 21.26× |
| game_values | 22.6 ms | 5.1 ms | 4.46× |
| game_helpers | 129.2 ms | 12.6 ms | 10.27× |
| game_untyped_members | 26.9 ms | 9.4 ms | 2.87× |
| game_strings | 26.3 ms | 11.6 ms | 2.26× |
| game_grid | 19.6 ms | 0.7 ms | 26.91× |
| game_packed | 20.5 ms | 2.1 ms | 9.78× |
| game_names | 26.3 ms | 8.5 ms | 3.11× |
| game_vectors | 9.6 ms | 1.6 ms | 6.05× |
| game_ui | 10.0 ms | 6.9 ms | 1.45× |
| game_validity | 59.6 ms | 25.3 ms | 2.35× |
| game_hierarchy | 36.9 ms | 7.6 ms | 4.85× |
| dict_string_keys | 13.5 ms | 4.7 ms | 2.91× |
| dict_name_keys | 7.4 ms | 2.5 ms | 3.02× |
| dict_typed | 12.8 ms | 4.5 ms | 2.83× |
| dict_iterate | 6.8 ms | 2.6 ms | 2.62× |
| dict_get_default | 46.9 ms | 12.6 ms | 3.74× |
| untyped_containers | 36.3 ms | 10.6 ms | 3.41× |
| script_engine_props | 19.0 ms | 15.1 ms | 1.26× |
| engine_object_calls | 10.7 ms | 5.5 ms | 1.93× |
| game_autoloads | 14.5 ms | 3.5 ms | 4.13× |
| game_spawn | 12.4 ms | 3.2 ms | 3.90× |
| game_typed_literals | 18.8 ms | 12.4 ms | 1.52× |
| game_typed_loops | 11.0 ms | 2.7 ms | 4.16× |
| game_utilities | 27.4 ms | 3.7 ms | 7.46× |
| game_callables | 9.5 ms | 4.8 ms | 1.99× |
| game_casts | 9.6 ms | 4.3 ms | 2.24× |
| game_coroutines | 14.0 ms | 5.3 ms | 2.65× |
| game_duplicate | 9.7 ms | 8.4 ms | 1.16× |
| game_lambdas | 14.4 ms | 7.5 ms | 1.91× |
| game_self_lambdas | 10.4 ms | 4.6 ms | 2.25× |
| game_variant_utilities | 20.3 ms | 7.4 ms | 2.75× |
| engine_variant_args | 14.8 ms | 9.4 ms | 1.58× |
| game_await | 9.4 ms | 8.9 ms | 1.05× |
| game_self_args | 10.3 ms | 2.7 ms | 3.75× |
| game_member_lines | 18.4 ms | 1.7 ms | 10.80× |
| game_untyped_values | 25.1 ms | 6.6 ms | 3.81× |
| game_setters | 15.5 ms | 2.3 ms | 6.79× |
| game_instances | 20.8 ms | 13.6 ms | 1.53× |
| game_script_values | 12.8 ms | 5.6 ms | 2.30× |
| engine_defaults | 12.3 ms | 9.6 ms | 1.29× |
| grit_sum_to | 116.0 ms | < 0.1 ms | > 1160× |
| grit_collatz_steps | 773.9 ms | 25.3 ms | 30.60× |
| grit_count_primes | 110.4 ms | 4.8 ms | 23.22× |
| grit_mandelbrot | 189.2 ms | 8.9 ms | 21.23× |
| grit_particles | 19.1 ms | 2.9 ms | 6.62× |
| grit_build_text | 13.2 ms | 10.3 ms | 1.28× |
| grit_count_keys | 49.1 ms | 13.0 ms | 3.79× |
| grit_spawn_nodes | 15.4 ms | 15.0 ms | 1.02× |
| grit_node_properties | 44.8 ms | 24.3 ms | 1.85× |
| grit_self_properties | 31.0 ms | 19.8 ms | 1.57× |

## Fixes for 1.0.0-rc2.4, and code placement (2026-12-08)

The work since the table above fixed behaviour (constants computed on the
device, scripts naming the editor's classes, compressed scenes, export
files) and added no speed work. An interleaved A/B of the compiler and
runtime from before it against the ones after (nine runs each) found every
benchmark within 3 %, except:

- untyped_logic +4.4 %, engine_variant_args +3.3 %, game_coroutines
  +3.0 %. Their release machine code is identical in both builds (only
  the labels of error-message strings differ). The release library also
  holds the editor's code (toolchain downloads, export, the progress
  window), linked ahead of the runtime; it grew by about 64 KB, which moved
  every function after it. A release library without the editor's code
  moved them again and recovered none of the three (−2.8 % to +2.5 % across
  the benchmarks, −0.1 % on average), so it was not adopted.
- game_folded_divisors 0.6 → 2.0 ms. The earlier compiler computed `**` of
  constants on the machine that built the game, whose result can differ
  from the device's; such constants are now computed once on the device,
  and a divisor among them still divides as a constant. It runs 24× faster
  than the interpreter.

A packed array kept from a function's result (game_packed_temporaries)
costs nothing extra: the kept value shares the array of the Variant it
came from, so nothing is copied.
