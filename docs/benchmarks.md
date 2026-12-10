# Benchmarks

How much faster a GDNC-compiled game runs than the same game interpreted,
measured on what players run: release exports (requirements.md §6.6).

## Latest: release exports

Written by `python3 tools/bench.py --runs 9 --write docs/benchmarks.md`.

By category (§6.6):

- **Typed maths** (typed_int, typed_float, typed_calls, vector_math,
  indexing, typed_builtin): 2.1–16× faster than the interpreter.
- **Untyped logic** (untyped_logic, dynamic_calls, untyped_containers):
  3.3–4.6× faster. In release builds a call by name on an object with a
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
  through the script first, as the interpreter's does. Reached through a
  variable of their engine class (game_scripted_props), 2.2× faster.
- **Game-shaped code** (the `game_*` benchmarks: script-typed members and
  calls, copies, typed arrays, conversions, loops, `match`, values built
  from components, helper functions, members by name, Strings, grid
  maths, packed arrays, names compared, 3D maths, user-interface text,
  objects checked for validity, methods through a class hierarchy, a
  packed array kept from a function's result, a typed Array of a script
  class taken from an untyped value): 1.18–51× faster. The least gain is
  where most of the time is the engine's own work: a typed Array taken
  from an untyped value (game_typed_checks, 1.18×), where each assignment
  asks the engine for the Array's element type, user-interface text and
  names passed to and from the engine (game_ui, 1.46×) and Strings copied
  around (game_strings, 2.20×).
- **Dictionaries** (the `dict_*` benchmarks: String, StringName and typed
  keys, iteration): 2.6–2.9× faster. Reads with int, StringName and
  String keys find the entry in the engine's memory, and so do writes to
  a key that is already there; new keys are added by the engine. `get()`
  with a default that is a new Array or Dictionary (dict_get_default) is
  3.8× faster: the default is only built when the key is missing.
- **Common patterns** (engine methods returning objects, autoloads, a
  scripted scene instantiated, typed literals, typed loops, utility
  functions, a lambda called, casts, coroutines, a node duplicated):
  1.15–7.2× faster. The least gain is a scripted node duplicated
  (game_duplicate, 1.15×), mostly the engine's own copying, and typed
  literals built in a loop (game_typed_literals, 1.50×), mostly the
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
  engine methods given their defaults (engine_defaults, 1.29×), mostly the
  engine's own work.
- **Constants Godot folds** (game_folded_constants, game_folded_divisors:
  math functions and `**` of constants): 22–40× faster. Their value can
  depend on the machine, so compiled code computes them once on the
  device, as the interpreter does when it loads the script.
- **A sieve of Eratosthenes** (primes up to 20,000,000 in packed arrays,
  as a user wrote one to compare GDNC with C++): typed (game_sieve)
  11.9× faster, untyped (game_sieve_untyped) 2.6× faster. Untyped, every
  operation checks the types of its values at run time, as GDScript's
  must; typed, the loops are plain machine arithmetic. game_sieve_array,
  the same count written as a textbook segmented sieve often is (marks in
  an `Array[bool]`, segments of √20,000,000, members for the primes and
  the count), is 5.1× faster: each mark is a whole Variant whose every
  write GDScript checks (read-only, shared, of type bool), and its 4,473
  segments each refill and sweep every small prime. A `PackedByteArray`
  and segments of about 32 KB, as game_sieve has, are what make it fast.
- **Grit's benchmarks** (the `grit_*` benchmarks, ported unchanged from
  [Grit](https://github.com/DasDarki/grit) with its inputs): 1.04–29×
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

Machine: Apple M4 (macOS). Godot 4.8.rc3, measured 2026-12-10 20:27 GMT.

<!-- release results -->

| Benchmark | Interpreted | Compiled | Speed-up |
| --- | ---: | ---: | ---: |
| typed_int | 62.1 ms | 3.8 ms | 16.28× |
| typed_float | 41.5 ms | 4.9 ms | 8.48× |
| untyped_logic | 79.8 ms | 21.1 ms | 3.79× |
| vector_math | 17.5 ms | 8.4 ms | 2.09× |
| node_properties | 15.3 ms | 8.8 ms | 1.73× |
| engine_calls | 9.2 ms | 7.5 ms | 1.24× |
| typed_builtin | 8.2 ms | 2.6 ms | 3.12× |
| indexing | 29.5 ms | 4.7 ms | 6.34× |
| dynamic_calls | 13.6 ms | 2.9 ms | 4.62× |
| signal_dispatch | 35.4 ms | 16.7 ms | 2.13× |
| typed_calls | 42.4 ms | 2.7 ms | 15.45× |
| game_members | 8.7 ms | 0.5 ms | 16.23× |
| game_copies | 4.5 ms | 1.5 ms | 3.03× |
| game_typed_arrays | 20.4 ms | 2.8 ms | 7.24× |
| game_object_calls | 32.6 ms | 2.9 ms | 11.10× |
| game_conversions | 23.7 ms | 7.3 ms | 3.25× |
| game_loops | 23.8 ms | 6.1 ms | 3.90× |
| game_match | 55.4 ms | 2.7 ms | 20.51× |
| game_values | 22.7 ms | 5.1 ms | 4.47× |
| game_helpers | 128.3 ms | 13.1 ms | 9.82× |
| game_untyped_members | 27.0 ms | 9.4 ms | 2.87× |
| game_strings | 26.4 ms | 12.0 ms | 2.20× |
| game_grid | 19.5 ms | 0.4 ms | 51.25× |
| game_packed | 20.4 ms | 2.1 ms | 9.82× |
| game_names | 26.8 ms | 8.9 ms | 3.01× |
| game_vectors | 12.0 ms | 1.6 ms | 7.50× |
| game_ui | 9.9 ms | 6.8 ms | 1.46× |
| game_validity | 59.6 ms | 24.1 ms | 2.47× |
| game_hierarchy | 37.0 ms | 7.7 ms | 4.79× |
| dict_string_keys | 13.6 ms | 4.7 ms | 2.87× |
| dict_name_keys | 7.3 ms | 2.6 ms | 2.80× |
| dict_typed | 12.7 ms | 4.4 ms | 2.86× |
| dict_iterate | 6.6 ms | 2.6 ms | 2.55× |
| dict_get_default | 46.8 ms | 12.2 ms | 3.84× |
| untyped_containers | 36.3 ms | 11.0 ms | 3.31× |
| script_engine_props | 19.2 ms | 15.0 ms | 1.28× |
| engine_object_calls | 10.6 ms | 5.1 ms | 2.07× |
| game_autoloads | 14.4 ms | 3.8 ms | 3.73× |
| game_spawn | 12.7 ms | 3.3 ms | 3.88× |
| game_typed_literals | 18.8 ms | 12.6 ms | 1.50× |
| game_typed_loops | 11.2 ms | 2.7 ms | 4.18× |
| game_utilities | 28.5 ms | 3.9 ms | 7.23× |
| game_callables | 9.6 ms | 4.8 ms | 1.98× |
| game_casts | 9.7 ms | 4.5 ms | 2.15× |
| game_coroutines | 14.4 ms | 2.9 ms | 4.94× |
| game_duplicate | 9.7 ms | 8.5 ms | 1.15× |
| game_lambdas | 14.3 ms | 7.6 ms | 1.89× |
| game_self_lambdas | 10.6 ms | 4.5 ms | 2.35× |
| game_variant_utilities | 20.4 ms | 7.4 ms | 2.76× |
| engine_variant_args | 14.7 ms | 9.5 ms | 1.55× |
| game_await | 9.4 ms | 9.0 ms | 1.04× |
| game_self_args | 10.6 ms | 2.7 ms | 3.95× |
| game_member_lines | 18.6 ms | 1.8 ms | 10.64× |
| game_untyped_values | 25.2 ms | 5.8 ms | 4.31× |
| game_setters | 15.4 ms | 2.5 ms | 6.28× |
| game_instances | 20.6 ms | 11.9 ms | 1.73× |
| game_script_values | 12.3 ms | 5.5 ms | 2.24× |
| engine_defaults | 12.4 ms | 9.6 ms | 1.29× |
| game_folded_constants | 109.0 ms | 2.7 ms | 40.13× |
| game_folded_divisors | 44.1 ms | 2.0 ms | 21.99× |
| game_packed_temporaries | 10.5 ms | 2.3 ms | 4.55× |
| game_typed_checks | 10.2 ms | 8.7 ms | 1.18× |
| game_scripted_props | 33.7 ms | 15.5 ms | 2.18× |
| game_sieve | 743.7 ms | 62.7 ms | 11.86× |
| game_sieve_untyped | 1145.7 ms | 449.0 ms | 2.55× |
| game_sieve_array | 910.7 ms | 180.1 ms | 5.06× |
| untyped_len | 44.1 ms | 19.1 ms | 2.31× |
| grit_sum_to | 97.9 ms | < 0.1 ms | > 979× |
| grit_collatz_steps | 769.9 ms | 26.6 ms | 28.95× |
| grit_count_primes | 110.3 ms | 5.0 ms | 22.27× |
| grit_mandelbrot | 190.4 ms | 9.0 ms | 21.11× |
| grit_particles | 18.7 ms | 2.9 ms | 6.47× |
| grit_build_text | 13.1 ms | 10.3 ms | 1.27× |
| grit_count_keys | 48.5 ms | 13.3 ms | 3.64× |
| grit_spawn_nodes | 15.5 ms | 14.9 ms | 1.04× |
| grit_node_properties | 45.5 ms | 23.4 ms | 1.94× |
| grit_self_properties | 30.2 ms | 17.9 ms | 1.68× |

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

## Latest figures before len(), stored values and the debugger fix (2026-12-10)

The table that stood at the top of this file before the work below (nine
runs each, same machine; untyped_len and game_sieve_array were added from
a later nine-run measurement). Real projects were not measured again.

| Benchmark | Interpreted | Compiled | Speed-up |
| --- | ---: | ---: | ---: |
| typed_int | 61.7 ms | 3.9 ms | 15.72× |
| typed_float | 41.5 ms | 4.9 ms | 8.52× |
| untyped_logic | 79.7 ms | 20.8 ms | 3.83× |
| vector_math | 17.5 ms | 8.4 ms | 2.09× |
| node_properties | 15.4 ms | 8.9 ms | 1.73× |
| engine_calls | 9.3 ms | 7.5 ms | 1.25× |
| typed_builtin | 8.1 ms | 2.5 ms | 3.21× |
| indexing | 29.4 ms | 4.7 ms | 6.32× |
| dynamic_calls | 13.5 ms | 2.9 ms | 4.62× |
| signal_dispatch | 35.7 ms | 16.3 ms | 2.20× |
| typed_calls | 42.3 ms | 2.7 ms | 15.42× |
| game_members | 8.6 ms | 0.5 ms | 16.39× |
| game_copies | 4.5 ms | 1.5 ms | 3.13× |
| game_typed_arrays | 20.2 ms | 2.7 ms | 7.36× |
| game_object_calls | 32.4 ms | 2.8 ms | 11.64× |
| game_conversions | 24.9 ms | 7.4 ms | 3.37× |
| game_loops | 23.8 ms | 5.9 ms | 4.06× |
| game_match | 55.2 ms | 2.6 ms | 21.25× |
| game_values | 22.7 ms | 5.0 ms | 4.56× |
| game_helpers | 128.6 ms | 12.9 ms | 10.00× |
| game_untyped_members | 27.0 ms | 9.3 ms | 2.91× |
| game_strings | 26.4 ms | 11.7 ms | 2.25× |
| game_grid | 19.6 ms | 0.4 ms | 51.48× |
| game_packed | 20.5 ms | 2.1 ms | 9.84× |
| game_names | 26.4 ms | 8.6 ms | 3.07× |
| game_vectors | 11.8 ms | 1.6 ms | 7.41× |
| game_ui | 9.9 ms | 6.8 ms | 1.45× |
| game_validity | 60.0 ms | 23.5 ms | 2.55× |
| game_hierarchy | 37.2 ms | 7.6 ms | 4.91× |
| dict_string_keys | 13.4 ms | 4.7 ms | 2.85× |
| dict_name_keys | 7.3 ms | 2.5 ms | 2.90× |
| dict_typed | 12.6 ms | 4.5 ms | 2.84× |
| dict_iterate | 6.7 ms | 2.6 ms | 2.60× |
| dict_get_default | 46.7 ms | 12.1 ms | 3.87× |
| untyped_containers | 36.0 ms | 11.0 ms | 3.28× |
| script_engine_props | 19.1 ms | 14.9 ms | 1.29× |
| engine_object_calls | 10.5 ms | 5.2 ms | 2.02× |
| game_autoloads | 14.4 ms | 3.5 ms | 4.06× |
| game_spawn | 12.6 ms | 3.1 ms | 4.13× |
| game_typed_literals | 18.8 ms | 12.4 ms | 1.52× |
| game_typed_loops | 11.0 ms | 2.7 ms | 4.15× |
| game_utilities | 28.4 ms | 4.0 ms | 7.11× |
| game_callables | 9.5 ms | 4.9 ms | 1.96× |
| game_casts | 9.6 ms | 4.5 ms | 2.13× |
| game_coroutines | 13.9 ms | 2.9 ms | 4.80× |
| game_duplicate | 10.0 ms | 8.4 ms | 1.18× |
| game_lambdas | 14.2 ms | 7.5 ms | 1.89× |
| game_self_lambdas | 10.6 ms | 4.5 ms | 2.34× |
| game_variant_utilities | 20.3 ms | 7.5 ms | 2.71× |
| engine_variant_args | 14.7 ms | 9.4 ms | 1.57× |
| game_await | 9.4 ms | 9.0 ms | 1.05× |
| game_self_args | 10.5 ms | 2.7 ms | 3.85× |
| game_member_lines | 18.6 ms | 1.7 ms | 10.89× |
| game_untyped_values | 25.1 ms | 6.4 ms | 3.93× |
| game_setters | 15.4 ms | 2.3 ms | 6.64× |
| game_instances | 20.8 ms | 11.7 ms | 1.78× |
| game_script_values | 12.4 ms | 5.5 ms | 2.26× |
| engine_defaults | 12.4 ms | 9.6 ms | 1.29× |
| game_folded_constants | 116.1 ms | 2.7 ms | 42.87× |
| game_folded_divisors | 44.2 ms | 2.0 ms | 22.09× |
| game_packed_temporaries | 10.3 ms | 2.2 ms | 4.67× |
| game_typed_checks | 10.3 ms | 8.8 ms | 1.17× |
| game_scripted_props | 33.4 ms | 15.6 ms | 2.14× |
| game_sieve | 740.4 ms | 62.8 ms | 11.78× |
| game_sieve_untyped | 1144.3 ms | 457.4 ms | 2.50× |
| game_sieve_array | 916.6 ms | 179.9 ms | 5.09× |
| untyped_len | 44.4 ms | 19.1 ms | 2.32× |
| grit_sum_to | 98.0 ms | < 0.1 ms | > 980× |
| grit_collatz_steps | 771.4 ms | 27.5 ms | 28.00× |
| grit_count_primes | 110.4 ms | 5.0 ms | 22.27× |
| grit_mandelbrot | 190.8 ms | 9.5 ms | 20.07× |
| grit_particles | 18.8 ms | 3.0 ms | 6.34× |
| grit_build_text | 13.2 ms | 10.6 ms | 1.25× |
| grit_count_keys | 48.2 ms | 13.1 ms | 3.67× |
| grit_spawn_nodes | 15.2 ms | 14.9 ms | 1.02× |
| grit_node_properties | 45.1 ms | 23.1 ms | 1.95× |
| grit_self_properties | 29.9 ms | 17.9 ms | 1.67× |

## len(), stored values, static builtin methods and the debugger (2026-12-10)

Since this table, `len()` reads sizes natively, values stored into untyped
variables and typed constructors skip godot-cpp's engine round trips,
static builtin methods are called through the engine's method pointer,
and compiled code is no longer slower than interpreted under the editor's
debugger (debug builds only; release code never calls it). Each was
measured with nine interleaved runs against the build before it; the
details are in [benchmarks-history.md](benchmarks-history.md).

Against the table above, game_untyped_values is 9 % faster (6.4 to
5.8 ms), as the interleaved runs found, and grit_mandelbrot 5 %. Rows that
moved the other way by up to 9 % (game_setters, game_autoloads,
game_spawn) are 2 to 4 ms benchmarks where one table step (0.1 ms) is 3 to
5 %: the interleaved runs flagged none of them but game_autoloads, whose
10 % was code placement (identical machine code in both builds). Every benchmark stays faster compiled than interpreted.
