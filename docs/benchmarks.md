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
  (script_engine_props) are 1.3× faster: the lookup by name has to go
  through the script first, as the interpreter's does.
- **Game-shaped code** (the `game_*` benchmarks: script-typed members and
  calls, copies, typed arrays, conversions, loops, `match`, values built
  from components, helper functions, members by name, Strings, grid
  maths, packed arrays, names compared, 3D maths, user-interface text,
  objects checked for validity, methods through a class hierarchy, a
  packed array kept from a function's result, a typed Array of a script
  class taken from an untyped value): 1.19–27× faster. The least gain is
  where most of the time is the engine's own work: a typed Array taken
  from an untyped value (game_typed_checks, 1.19×), where each assignment
  asks the engine for the Array's element type, user-interface text and
  names passed to and from the engine (game_ui, 1.47×) and Strings copied
  around (game_strings, 2.23×).
- **Dictionaries** (the `dict_*` benchmarks: String, StringName and typed
  keys, iteration): 2.6–3.0× faster. Reads with int, StringName and
  String keys find the entry in the engine's memory, and so do writes to
  a key that is already there; new keys are added by the engine. `get()`
  with a default that is a new Array or Dictionary (dict_get_default) is
  3.8× faster: the default is only built when the key is missing.
- **Common patterns** (engine methods returning objects, autoloads, a
  scripted scene instantiated, typed literals, typed loops, utility
  functions, a lambda called, casts, coroutines, a node duplicated):
  1.18–7.5× faster. The least gain is a scripted node duplicated
  (game_duplicate, 1.18×), mostly the engine's own copying, and typed
  literals built in a loop (game_typed_literals, 1.52×), mostly the
  engine building typed containers.
- **Patterns a second look at the compiled output found** (lambdas made
  and passed to filter() and others, lambdas reading their object's
  members, utility functions taking Variants, engine methods taking or
  returning Variants, an await resumed by a signal, `self` and a method
  used as values, members read over several lines, untyped values,
  members set directly and by name, objects made and dropped, a class held
  in a variable, engine methods given their defaults): 1.07–11× faster.
  The least gain is a coroutine suspended and resumed by a signal
  (game_await, 1.07×), mostly the engine's signal and Callable work, and
  engine methods given their defaults (engine_defaults, 1.28×), mostly the
  engine's own work.
- **Constants Godot folds** (game_folded_constants, game_folded_divisors:
  math functions and `**` of constants): 24–43× faster. Their value can
  depend on the machine, so compiled code computes them once on the
  device, as the interpreter does when it loads the script.
- **Grit's benchmarks** (the `grit_*` benchmarks, ported unchanged from
  [Grit](https://github.com/DasDarki/grit) with its inputs): 1.03–31×
  faster; `grit_sum_to` is reduced to a formula by the C++ compiler. See
  [the history](benchmarks-history.md#grits-benchmarks-and-what-they-led-to-2026-11-30)
  for a comparison with Grit's published times.
- **Real projects** (`tools/real_projects_check.py`, release exports):
  battle-board's seeded computer-against-computer matches run 5.62× faster
  compiled (the board AI 5.60×, the fight AI 6.25×, the fight simulation
  6.65×). monsters' measure, the slowest frame of each second, is noisy;
  compiled is ahead (1.66×). Most of monsters' frame is the engine's own
  work: its physics step takes the same time in both builds (0.8 ms), and
  of the samples where the host's main thread was busy during a match
  (tools/profiler.py), about half had no script on the stack, a third
  were engine methods that scripts called, and one in seven was compiled
  GDScript itself.

Machine: Apple M4 (macOS). Godot 4.8.rc2, measured 2026-12-08 15:31 GMT.

<!-- release results -->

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

## Latest figures before the optimisation round (2026-12-08)

The table that stood at the top of this file before the work below (nine
runs each, same machine; game_typed_checks was added during that work).
Real projects then: battle-board 5.43× (board AI 5.40×, fight AI 5.98×,
fight simulation 6.61×), monsters 1.66×.

Release exports on Godot 4.8 rc2, measured 2026-12-08 04:26 GMT:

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

## Script constants' new() and typed-array checks (2026-12-08)

Two places where compiled code took a lock in the engine on every call,
which the interpreter does not:

- `new()` on a script held in a constant (a preloaded class) took a
  reference to the script and looked up its compiled script each call.
  The compiled script is now found once, and the constant, which lives as
  long as the code, needs no reference.
- Checking that an Array's element type is a script class (assigning to a
  typed Array from an untyped value) looked up the compiled script too.
  The usual case, the class's own script, is now compared directly.

An interleaved A/B of the compiler and runtime from before and after (nine
runs each) found every benchmark within 3 %, except game_typed_checks
−15.7 %, game_instances −11.3 %, game_copies −8.9 %, game_validity −5.6 %,
untyped_logic −4.7 % and game_strings +4.2 %. game_strings' generated
code is identical in both builds, and its release machine code differs
only in line numbers and labels: code placement. battle-board's matches
went from 5.43× to 5.62× faster than interpreted.

Profiles of the three real projects (tools/profiler.py) found no further
general gain: most of their time is the engine's own work (drawing,
physics, engine methods scripts call) or reference counting the
interpreter does too. Reading members by name on objects with a compiled
script, the largest part left in compiled code, is about 1 % of
star-raiders' main thread, too little for a cache of its own.
