# Benchmarks

How much faster a GDNC-compiled game runs than the same game interpreted,
measured on what players run: release exports (requirements.md §6.6).

## Latest: release exports

Written by `python3 tools/bench.py --runs 9 --write docs/benchmarks.md`.

By category (§6.6):

- **Typed maths** (typed_int, typed_float, typed_calls, vector_math,
  indexing, typed_builtin): 2.2–17× faster than the interpreter.
- **Untyped logic** (untyped_logic, dynamic_calls, untyped_containers):
  3.2–4.8× faster. In release builds a call by name on an object with a
  compiled script calls its method directly (dynamic_calls).
- **Signals into script methods** (signal_dispatch): 2.1× faster.
- **Engine-heavy code** (node_properties, engine_calls): 1.2–1.8× faster.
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
  class taken from an untyped value): 1.18–52× faster. The least gain is
  where most of the time is the engine's own work: a typed Array taken
  from an untyped value (game_typed_checks, 1.18×), where each assignment
  asks the engine for the Array's element type, user-interface text and
  names passed to and from the engine (game_ui, 1.55×) and Strings copied
  around (game_strings, 2.17×).
- **Dictionaries** (the `dict_*` benchmarks: String, StringName and typed
  keys, iteration): 2.6–2.9× faster. Reads with int, StringName and
  String keys find the entry in the engine's memory, and so do writes to
  a key that is already there; new keys are added by the engine. `get()`
  with a default that is a new Array or Dictionary (dict_get_default) is
  3.8× faster: the default is only built when the key is missing.
- **Common patterns** (engine methods returning objects, autoloads, a
  scripted scene instantiated, typed literals, typed loops, utility
  functions, a lambda called, casts, coroutines, a node duplicated):
  1.15–7.3× faster. The least gain is a scripted node duplicated
  (game_duplicate, 1.15×), mostly the engine's own copying, and typed
  literals built in a loop (game_typed_literals, 1.51×), mostly the
  engine building typed containers.
- **Patterns a second look at the compiled output found** (lambdas made
  and passed to filter() and others, lambdas reading their object's
  members, utility functions taking Variants, engine methods taking or
  returning Variants, an await resumed by a signal, `self` and a method
  used as values, members read over several lines, untyped values,
  members set directly and by name, objects made and dropped, a class held
  in a variable, engine methods given their defaults): 1.05–11× faster.
  The least gain is a coroutine suspended and resumed by a signal
  (game_await, 1.05×), mostly the engine's signal and Callable work, and
  engine methods given their defaults (engine_defaults, 1.29×), mostly the
  engine's own work.
- **Constants Godot folds** (game_folded_constants, game_folded_divisors:
  math functions and `**` of constants): 22–41× faster. Their value can
  depend on the machine, so compiled code computes them once on the
  device, as the interpreter does when it loads the script.
- **A sieve of Eratosthenes** (primes up to 20,000,000 in packed arrays,
  as a user wrote one to compare GDNC with C++): typed (game_sieve)
  11.6× faster, untyped (game_sieve_untyped) 2.6× faster. Untyped, every
  operation checks the types of its values at run time, as GDScript's
  must; typed, the loops are plain machine arithmetic. game_sieve_array,
  the same count written as a textbook segmented sieve often is (marks in
  an `Array[bool]`, segments of √20,000,000, members for the primes and
  the count), is 14× faster, about as fast as game_sieve: a typed local
  array that never leaves its function is held as plain values, bools
  here, where GDScript keeps each mark as a whole Variant and checks every
  write to it (read-only, shared, of type bool).
- **Untyped code** (untyped locals as code often has them: an audio-style
  filter, loops over untyped counts indexing a packed array, game state
  kept in range with `clamp()`, `lerp()`, `max()` and `min()`, movement
  with vector locals; `len()` of untyped values): 2.5–50× faster
  (game_untyped_filter 13.9×, game_untyped_counts 27×,
  game_untyped_clamps 50×, game_untyped_vectors 5.5×, untyped_len 2.5×).
  An untyped local whose every value has one type (an int, a float, a
  bool, a vector, a Color...) is compiled as if declared with that type,
  wherever GDScript's own rules give the same result.
- **Grit's benchmarks** (the `grit_*` benchmarks, ported unchanged from
  [Grit](https://github.com/DasDarki/grit) with its inputs): 1.03–29×
  faster; `grit_sum_to` is reduced to a formula by the C++ compiler. See
  [the history](benchmarks-history.md#grits-benchmarks-and-what-they-led-to-2026-11-30)
  for a comparison with Grit's published times.
- **Real projects** (`tools/real_projects_check.py`, release exports):
  battle-board's seeded computer-against-computer matches run 5.67× faster
  compiled (the board AI 5.64×, the fight AI 6.00×, the fight simulation
  6.88×). monsters' measure, the slowest frame of each second, is noisy;
  compiled is ahead (1.48×). Most of monsters' frame is the engine's own
  work: its physics step takes the same time in both builds (0.8 ms), and
  of the samples where the host's main thread was busy during a match
  (tools/profiler.py), about half had no script on the stack, a third
  were engine methods that scripts called, and one in seven was compiled
  GDScript itself.

Machine: Apple M4 (macOS). Godot 4.8.stable, measured 2026-12-11 21:26 GMT.

<!-- release results -->

| Benchmark | Interpreted | Compiled | Speed-up |
| --- | ---: | ---: | ---: |
| typed_int | 61.3 ms | 3.7 ms | 16.73× |
| typed_float | 41.8 ms | 4.8 ms | 8.63× |
| untyped_logic | 79.2 ms | 20.8 ms | 3.80× |
| vector_math | 18.0 ms | 8.4 ms | 2.16× |
| node_properties | 15.6 ms | 8.9 ms | 1.75× |
| engine_calls | 9.2 ms | 7.4 ms | 1.24× |
| typed_builtin | 8.9 ms | 2.6 ms | 3.41× |
| indexing | 30.9 ms | 2.0 ms | 15.84× |
| dynamic_calls | 13.7 ms | 2.8 ms | 4.83× |
| signal_dispatch | 35.3 ms | 16.7 ms | 2.12× |
| typed_calls | 45.1 ms | 2.7 ms | 16.78× |
| game_members | 8.6 ms | 0.5 ms | 16.35× |
| game_copies | 4.6 ms | 1.5 ms | 3.09× |
| game_typed_arrays | 20.2 ms | 0.9 ms | 21.53× |
| game_object_calls | 31.9 ms | 2.8 ms | 11.21× |
| game_conversions | 25.3 ms | 6.9 ms | 3.65× |
| game_loops | 25.0 ms | 5.9 ms | 4.21× |
| game_match | 55.4 ms | 2.3 ms | 24.30× |
| game_values | 22.3 ms | 5.1 ms | 4.38× |
| game_helpers | 131.1 ms | 12.9 ms | 10.16× |
| game_untyped_members | 27.0 ms | 9.3 ms | 2.91× |
| game_strings | 25.9 ms | 11.9 ms | 2.17× |
| game_grid | 19.4 ms | 0.4 ms | 51.99× |
| game_packed | 19.4 ms | 2.1 ms | 9.35× |
| game_names | 26.8 ms | 8.8 ms | 3.04× |
| game_vectors | 11.9 ms | 1.1 ms | 10.73× |
| game_ui | 10.1 ms | 6.5 ms | 1.55× |
| game_validity | 60.0 ms | 23.9 ms | 2.51× |
| game_hierarchy | 36.6 ms | 7.5 ms | 4.85× |
| dict_string_keys | 13.7 ms | 4.7 ms | 2.91× |
| dict_name_keys | 7.3 ms | 2.6 ms | 2.83× |
| dict_typed | 12.7 ms | 4.5 ms | 2.80× |
| dict_iterate | 6.7 ms | 2.6 ms | 2.55× |
| dict_get_default | 46.7 ms | 12.2 ms | 3.83× |
| untyped_containers | 35.8 ms | 11.0 ms | 3.24× |
| script_engine_props | 18.8 ms | 14.9 ms | 1.26× |
| engine_object_calls | 10.6 ms | 5.1 ms | 2.08× |
| game_autoloads | 14.4 ms | 3.7 ms | 3.94× |
| game_spawn | 12.4 ms | 3.0 ms | 4.10× |
| game_typed_literals | 19.0 ms | 12.6 ms | 1.51× |
| game_typed_loops | 11.0 ms | 2.7 ms | 4.09× |
| game_utilities | 27.9 ms | 3.8 ms | 7.30× |
| game_callables | 9.2 ms | 4.2 ms | 2.16× |
| game_casts | 9.6 ms | 4.4 ms | 2.16× |
| game_coroutines | 14.4 ms | 2.9 ms | 4.96× |
| game_duplicate | 9.7 ms | 8.5 ms | 1.15× |
| game_lambdas | 14.3 ms | 7.6 ms | 1.88× |
| game_self_lambdas | 10.5 ms | 4.6 ms | 2.27× |
| game_variant_utilities | 20.4 ms | 2.7 ms | 7.69× |
| engine_variant_args | 14.7 ms | 9.4 ms | 1.57× |
| game_await | 9.5 ms | 9.0 ms | 1.05× |
| game_self_args | 10.6 ms | 2.7 ms | 3.87× |
| game_member_lines | 18.4 ms | 1.7 ms | 10.76× |
| game_untyped_values | 25.1 ms | 5.2 ms | 4.80× |
| game_setters | 15.3 ms | 2.3 ms | 6.61× |
| game_instances | 21.3 ms | 12.1 ms | 1.75× |
| game_script_values | 12.9 ms | 5.6 ms | 2.31× |
| engine_defaults | 12.4 ms | 9.6 ms | 1.29× |
| game_folded_constants | 109.9 ms | 2.7 ms | 40.63× |
| game_folded_divisors | 44.2 ms | 2.0 ms | 22.14× |
| game_packed_temporaries | 10.3 ms | 2.2 ms | 4.60× |
| game_typed_checks | 10.0 ms | 8.5 ms | 1.18× |
| game_scripted_props | 33.4 ms | 15.5 ms | 2.16× |
| game_sieve | 727.5 ms | 62.6 ms | 11.62× |
| game_sieve_untyped | 1130.9 ms | 441.2 ms | 2.56× |
| game_sieve_array | 912.2 ms | 65.2 ms | 13.99× |
| untyped_len | 45.0 ms | 17.9 ms | 2.52× |
| game_untyped_filter | 60.3 ms | 4.3 ms | 13.92× |
| game_untyped_counts | 35.1 ms | 1.3 ms | 27.35× |
| game_untyped_clamps | 35.2 ms | 0.7 ms | 49.81× |
| game_untyped_vectors | 20.3 ms | 3.7 ms | 5.52× |
| grit_sum_to | 97.5 ms | < 0.1 ms | > 975× |
| grit_collatz_steps | 757.9 ms | 26.0 ms | 29.17× |
| grit_count_primes | 110.5 ms | 4.7 ms | 23.39× |
| grit_mandelbrot | 189.4 ms | 8.9 ms | 21.18× |
| grit_particles | 19.1 ms | 2.9 ms | 6.56× |
| grit_build_text | 13.4 ms | 10.5 ms | 1.28× |
| grit_count_keys | 48.1 ms | 12.9 ms | 3.73× |
| grit_spawn_nodes | 15.3 ms | 14.8 ms | 1.03× |
| grit_node_properties | 44.4 ms | 23.2 ms | 1.91× |
| grit_self_properties | 29.6 ms | 18.0 ms | 1.64× |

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

## Latest figures before rc4's work (2026-12-10)

The table that stood at the top of this file before the work below (nine
runs each, same machine).

Release exports on Godot 4.8 rc3, measured 2026-12-10 20:27 GMT:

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

## Godot 4.8 stable, type inference, native arrays and the matrix (2026-12-11)

Since this table, GDNC targets Godot 4.8 stable; untyped locals whose
every value has one type are compiled as typed (ints, floats and bools,
loop counts, the results of `max()`, `min()`, `clamp()` and `lerp()`,
vectors and other plain values); a typed local Array of bools, ints or
floats that never leaves its function is a native buffer; and
`tools/matrix_check.py`, which times every builtin operation typed and
untyped, took the cases slower than interpreted from 540 to about 130.
Each change was measured with nine interleaved runs against the build
before it, and only the functions it changed moved (placement proofs);
the details are in the CHANGELOG.

Against the table above: indexing −57 % (6.3× to 15.8× the
interpreter), game_typed_arrays −68 %, game_sieve_array −64 % (5.1× to
14×), game_variant_utilities −64 %, game_vectors −31 %, game_match
−15 %, game_callables −12 %, game_untyped_values −10 %, game_spawn −9 %,
game_setters −8 %. game_untyped_filter, game_untyped_counts,
game_untyped_clamps and game_untyped_vectors are new. Rows up by 1–2 %
(dict_typed, game_instances, game_script_values and others) are one table
step (0.1 ms) on 2–8 ms benchmarks, with machine code the interleaved
runs found unchanged. Every benchmark stays faster compiled than
interpreted. Real projects: battle-board 5.67× (5.68× before: it is
written typed, so these changes barely reach it), monsters 1.48×
(1.56×; its measure is noisy).
