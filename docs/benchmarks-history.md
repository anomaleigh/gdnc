# Benchmark history

Earlier measurements behind [benchmarks.md](benchmarks.md), newest first,
all of release exports, with the work behind each change. Older full
tables are summarised in [Figures over time](#figures-over-time-from-2026-12-01-2026-12-17)
and kept whole in git history.

## Objects freed in GDScript's order (2026-12-25)

rc7 against rc6.10, `layout_bench.py` (five layouts, 45 pairs). A loop
or `match` whose variables take stack slots that may still hold an object
now frees it when GDScript does: `game_match` +4 %, `game_typed_loops` and
`game_self_lambdas` +2 %. These are the cost of the right order, and each
stays more than twice as fast as interpreted. `grit_build_text` (+4 %),
`indexing`, `dynamic_calls` and the `dict_*` cases (about +2 %, up to 7 % in
one layout) run the same instructions as before, at other addresses and
stack offsets. The rest is unchanged.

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

## Latest figures before the work of 2026-12-19

The figures of 1.0.0-rc6.1 and 1.0.0-rc6.2.

Machine: Apple M4 (macOS). Godot 4.8.stable, measured 2026-12-18 05:05 GMT.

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


## Figures over time, from 2026-12-01 (2026-12-17)

The full table measured before each round of work, newest first, reduced to
one line each; the full tables are in this file's git history. The
geometric mean is of each table's multipliers (all but grit_sum_to), the
total is of its compiled medians; both cover only the benchmarks that table
had, which grew from 45 to 87. battle-board is its seeded matches' speed-up
where it was measured.

| Measured (GMT) | Godot | Before | Benchmarks | Geometric mean | Compiled total | battle-board |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| 2026-12-17 15:01 | 4.8 stable | the work of 2026-12-18 | 87 | 4.84× | 1103 ms | – |
| 2026-12-13 14:45 | 4.8 stable | the work of 2026-12-16 | 84 | 4.80× | 1124 ms | – |
| 2026-12-13 09:39 | 4.8 stable | the re-run of 2026-12-13 | 83 | 4.73× | 1135 ms | – |
| 2026-12-12 13:51 | 4.8 stable | the run of 2026-12-13 | 81 | 4.59× | 1181 ms | – |
| 2026-12-12 06:51 | 4.8 stable | the re-run of 2026-12-12 | 81 | 4.58× | 1184 ms | – |
| 2026-12-11 21:26 | 4.8 stable | the work of 2026-12-12 | 80 | 4.64× | 1117 ms | – |
| 2026-12-10 20:27 | 4.8 rc3 | rc4's work (2026-12-10) | 76 | 4.01× | 1247 ms | – |
| 2026-12-10 | – | len(), stored values and the debugger fix (2026-12-10) | 76 | 4.03× | 1253 ms | – |
| 2026-12-09 04:13 | 4.8 rc3 | the coroutine fixes and bridge speed-ups (2026-12-09) | 71 | 4.07× | 518 ms | – |
| 2026-12-08 15:31 | 4.8 rc2 | the output review and Godot 4.8 rc3 (2026-12-08) | 71 | 4.03× | 518 ms | 5.62× |
| 2026-12-08 04:26 | 4.8 rc2 | the optimisation round (2026-12-08) | 70 | 4.05× | 519 ms | 5.43× |
| 2026-12-06 16:14 | 4.8 rc2 | the 1.0.0-rc2.4 checks (2026-12-06) | 67 | 3.81× | 509 ms | 5.47× |
| 2026-12-05 22:05 | 4.8 rc2 | the second output audit (2026-12-06) | 55 | 3.48× | 510 ms | 4.94× |
| 2026-12-05 00:50 | 4.8 rc2 | the compiled-output work (2026-12-05) | 45 | 3.57× | 487 ms | 4.36× |
| 2026-12-02 23:35 | 4.8 rc1 | Godot 4.8 rc2 (2026-12-02) | 45 | 3.54× | 490 ms | 4.34× |
| 2026-12-02 16:25 | – | the refresh (2026-12-02) | 45 | 3.43× | 499 ms | 4.28× |
| 2026-12-01 20:25 | – | the 1.0 re-run (2026-12-01) | 45 | 3.50× | 490 ms | 4.42× |

Godot 4.8 rc2's template (2026-12-05) made three compiled benchmarks take
longer than on rc1: node_properties 9.2 to 10.1 ms, engine_calls 7.4 to
7.8 ms and grit_node_properties 23.7 to 25.8 ms. That was Godot's build, not
GDNC's: `bench.py --template-ab` ran the same GDNC library on rc1's and
rc2's official macOS templates and showed the same slowdown. rc2's template
gained the Vulkan driver (3.4 MB more code), which moved the engine's node
functions to other alignments with identical machine code (`set_position`
starts on a 64-byte boundary in rc1, 28 bytes past one in rc2).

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

## Web exports before linking (2026-12-15)

Compiled scripts as a module of their own beside the engine, the only method
then.

Measured 2026-12-15 on Godot 4.8 stable's web templates, in headless
Chrome 155 on an M4 Mac, with `python3 tools/web_bench.py`; every result
matched the interpreted game's.

Each figure is given against two interpreted exports:

- **standard:** Godot's default web template, which a game without GDNC
  normally ships on. This is what adding GDNC gives a game.
- **extensions:** the template with **Extensions Support**, which every
  game with a GDExtension needs, GDNC's included. Compiled games run on
  this one, so this is what compiling gives by itself. The template costs
  speed of its own: the game below runs 14 % slower on it, interpreted.

A real game, battle-board's ten computer-against-computer matches (median
of three release exports, played in turn; every build played the same
matches):

| Web build | Interpreted, standard | Interpreted, extensions | Compiled | vs standard | vs extensions |
| --- | ---: | ---: | ---: | ---: | ---: |
| single-threaded | 50.6 s | 57.9 s | 11.6 s | 4.3× | 5.0× |
| multi-threaded | 52.3 s | 59.5 s | 12.0 s | 4.3× | 4.9× |

On macOS the same matches run 5.7× faster.

Over the benchmarks (geometric mean of all but grit_sum_to, which takes no
measurable time compiled), compiled code is 3.6× faster than the standard
template and 3.8× than the extensions one single-threaded, 3.4× and 3.7×
multi-threaded. Typed maths is 3.3–33× faster, untyped logic 2.4–3.0×,
signals into script methods 1.3–1.5× and engine-heavy code 1.5–1.9×.

**Code that mostly calls the engine.** The game's library is a separate
WebAssembly module on the web, so a call into the engine costs about three
times what it does on desktop. These patterns do little else:

| Pattern | Benchmark |
| --- | --- |
| `await` on a signal | game_await |
| nodes created and added one by one | grit_spawn_nodes |
| engine methods returning Arrays, Dictionaries and packed arrays | engine_heap_results |
| engine properties of an object with a script of its own | script_engine_props |
| a scripted node duplicated | game_duplicate |
| engine methods taking or returning objects (multi-threaded) | engine_object_calls |
| user-interface text (multi-threaded) | game_ui |

**Download size.** battle-board (140 scripts), single-threaded,
gzipped: 13.3 MB of WebAssembly compiled against 9.6 MB interpreted on the
standard template. Of the 3.7 MB, 0.9 MB is the extensions template and
2.8 MB the game's own library.

Single-threaded (Godot's default for web exports), median of five:

| Benchmark | Interpreted, standard | Interpreted, extensions | Compiled | vs standard | vs extensions |
| --- | ---: | ---: | ---: | ---: | ---: |
| typed_int | 294.1 ms | 301.2 ms | 10.5 ms | 28.10× | 28.78× |
| typed_float | 232.8 ms | 232.6 ms | 7.1 ms | 32.81× | 32.79× |
| untyped_logic | 148.2 ms | 154.6 ms | 49.2 ms | 3.01× | 3.14× |
| vector_math | 87.7 ms | 87.3 ms | 12.8 ms | 6.83× | 6.80× |
| node_properties | 59.4 ms | 63.1 ms | 31.9 ms | 1.86× | 1.98× |
| engine_calls | 40.0 ms | 42.6 ms | 24.1 ms | 1.66× | 1.77× |
| typed_builtin | 40.9 ms | 41.1 ms | 10.6 ms | 3.87× | 3.89× |
| indexing | 60.8 ms | 63.5 ms | 6.6 ms | 9.18× | 9.59× |
| dynamic_calls | 23.9 ms | 26.1 ms | 10.0 ms | 2.38× | 2.60× |
| signal_dispatch | 69.0 ms | 83.0 ms | 46.4 ms | 1.49× | 1.79× |
| typed_calls | 74.0 ms | 81.8 ms | 3.8 ms | 19.48× | 21.51× |
| game_members | 26.4 ms | 29.9 ms | 1.9 ms | 14.06× | 15.94× |
| game_copies | 7.5 ms | 8.8 ms | 5.0 ms | 1.50× | 1.76× |
| game_typed_arrays | 107.3 ms | 105.7 ms | 3.1 ms | 34.24× | 33.71× |
| game_typed_paths | 11.7 ms | 12.1 ms | 3.5 ms | 3.35× | 3.46× |
| game_object_calls | 57.5 ms | 63.9 ms | 6.8 ms | 8.45× | 9.38× |
| game_conversions | 48.5 ms | 49.6 ms | 11.3 ms | 4.30× | 4.39× |
| game_loops | 43.9 ms | 49.3 ms | 11.4 ms | 3.84× | 4.32× |
| game_match | 270.7 ms | 276.3 ms | 7.8 ms | 34.68× | 35.40× |
| game_values | 118.8 ms | 121.1 ms | 12.4 ms | 9.58× | 9.76× |
| game_helpers | 255.7 ms | 317.9 ms | 36.7 ms | 6.98× | 8.67× |
| game_untyped_members | 52.2 ms | 58.4 ms | 33.6 ms | 1.55× | 1.74× |
| game_strings | 49.8 ms | 52.4 ms | 27.3 ms | 1.83× | 1.92× |
| game_grid | 38.8 ms | 39.8 ms | 1.5 ms | 26.57× | 27.23× |
| game_packed | 41.8 ms | 41.8 ms | 6.8 ms | 6.15× | 6.15× |
| game_names | 47.2 ms | 50.0 ms | 27.8 ms | 1.70× | 1.80× |
| game_vectors | 74.0 ms | 24.3 ms | 2.3 ms | 31.67× | 10.42× |
| game_shape_methods | 26.7 ms | 26.8 ms | 4.9 ms | 5.40× | 5.42× |
| game_ui | 21.1 ms | 22.9 ms | 20.0 ms | 1.05× | 1.14× |
| game_validity | 103.1 ms | 115.3 ms | 49.3 ms | 2.09× | 2.34× |
| game_object_compare | 43.3 ms | 45.3 ms | 26.6 ms | 1.63× | 1.70× |
| game_hierarchy | 69.4 ms | 74.3 ms | 16.2 ms | 4.29× | 4.59× |
| dict_string_keys | 26.5 ms | 29.1 ms | 10.8 ms | 2.45× | 2.68× |
| dict_name_keys | 14.5 ms | 15.5 ms | 7.4 ms | 1.94× | 2.08× |
| dict_typed | 25.3 ms | 28.3 ms | 9.5 ms | 2.66× | 2.98× |
| dict_iterate | 11.9 ms | 12.3 ms | 7.2 ms | 1.66× | 1.72× |
| dict_get_default | 67.0 ms | 72.9 ms | 27.9 ms | 2.40× | 2.62× |
| untyped_containers | 70.9 ms | 77.5 ms | 29.0 ms | 2.45× | 2.68× |
| script_engine_props | 42.6 ms | 51.3 ms | 45.0 ms | 0.95× | 1.14× |
| engine_object_calls | 22.5 ms | 22.9 ms | 21.2 ms | 1.06× | 1.08× |
| game_autoloads | 26.7 ms | 33.7 ms | 11.8 ms | 2.25× | 2.85× |
| game_spawn | 19.7 ms | 22.6 ms | 7.9 ms | 2.49× | 2.86× |
| game_typed_literals | 28.6 ms | 31.1 ms | 26.4 ms | 1.08× | 1.18× |
| game_typed_loops | 17.1 ms | 16.8 ms | 10.1 ms | 1.70× | 1.67× |
| game_utilities | 51.0 ms | 55.3 ms | 5.2 ms | 9.83× | 10.66× |
| game_callables | 21.3 ms | 22.0 ms | 17.8 ms | 1.20× | 1.24× |
| game_casts | 18.2 ms | 19.5 ms | 15.3 ms | 1.19× | 1.27× |
| game_coroutines | 25.1 ms | 27.3 ms | 6.5 ms | 3.88× | 4.22× |
| game_duplicate | 20.0 ms | 23.8 ms | 20.8 ms | 0.96× | 1.14× |
| game_lambdas | 25.3 ms | 28.2 ms | 21.4 ms | 1.18× | 1.32× |
| game_self_lambdas | 24.8 ms | 26.2 ms | 20.0 ms | 1.24× | 1.31× |
| game_variant_utilities | 49.5 ms | 55.8 ms | 7.3 ms | 6.77× | 7.63× |
| engine_variant_args | 31.1 ms | 34.3 ms | 27.5 ms | 1.13× | 1.25× |
| game_await | 14.1 ms | 16.5 ms | 23.2 ms | 0.61× | 0.71× |
| game_self_args | 19.7 ms | 23.4 ms | 12.0 ms | 1.64× | 1.95× |
| game_member_lines | 30.7 ms | 35.2 ms | 5.6 ms | 5.48× | 6.29× |
| game_untyped_values | 48.7 ms | 51.9 ms | 15.6 ms | 3.13× | 3.34× |
| game_setters | 30.0 ms | 33.1 ms | 8.8 ms | 3.39× | 3.75× |
| game_instances | 30.1 ms | 35.7 ms | 24.7 ms | 1.22× | 1.45× |
| game_script_values | 19.5 ms | 22.2 ms | 14.4 ms | 1.35× | 1.54× |
| engine_defaults | 19.0 ms | 19.1 ms | 15.1 ms | 1.25× | 1.26× |
| engine_heap_results | 101.9 ms | 101.7 ms | 115.9 ms | 0.88× | 0.88× |
| game_folded_constants | 234.6 ms | 239.8 ms | 13.3 ms | 17.70× | 18.09× |
| game_folded_divisors | 83.3 ms | 84.9 ms | 6.9 ms | 12.03× | 12.26× |
| game_packed_temporaries | 18.9 ms | 19.8 ms | 7.1 ms | 2.66× | 2.78× |
| game_typed_checks | 17.6 ms | 17.6 ms | 6.6 ms | 2.67× | 2.66× |
| game_scripted_props | 84.7 ms | 102.5 ms | 54.8 ms | 1.55× | 1.87× |
| game_sieve | 1413.2 ms | 1466.2 ms | 190.3 ms | 7.43× | 7.70× |
| game_sieve_untyped | 1929.7 ms | 2001.8 ms | 1000.2 ms | 1.93× | 2.00× |
| game_sieve_array | 1376.0 ms | 1481.0 ms | 147.8 ms | 9.31× | 10.02× |
| untyped_len | 69.2 ms | 74.7 ms | 26.3 ms | 2.63× | 2.84× |
| game_untyped_filter | 108.3 ms | 105.5 ms | 14.6 ms | 7.40× | 7.20× |
| game_untyped_counts | 64.0 ms | 69.9 ms | 4.5 ms | 14.18× | 15.50× |
| game_untyped_clamps | 78.6 ms | 88.7 ms | 2.6 ms | 29.90× | 33.71× |
| game_untyped_int_utilities | 35.7 ms | 38.6 ms | 7.2 ms | 4.94× | 5.33× |
| game_untyped_vectors | 45.6 ms | 46.6 ms | 5.4 ms | 8.42× | 8.62× |
| game_untyped_packed_loops | 79.8 ms | 85.7 ms | 61.9 ms | 1.29× | 1.38× |
| grit_sum_to | 178.6 ms | 170.3 ms | 0.0 ms | 3571.40× | 3406.30× |
| grit_collatz_steps | 1320.1 ms | 1370.1 ms | 71.7 ms | 18.41× | 19.10× |
| grit_count_primes | 207.5 ms | 224.7 ms | 6.7 ms | 30.93× | 33.49× |
| grit_mandelbrot | 387.9 ms | 406.1 ms | 24.5 ms | 15.86× | 16.60× |
| grit_particles | 40.3 ms | 41.0 ms | 8.9 ms | 4.51× | 4.58× |
| grit_build_text | 19.4 ms | 22.2 ms | 18.8 ms | 1.03× | 1.18× |
| grit_count_keys | 92.7 ms | 105.3 ms | 28.4 ms | 3.26× | 3.71× |
| grit_spawn_nodes | 21.5 ms | 26.9 ms | 26.3 ms | 0.82× | 1.02× |
| grit_node_properties | 88.5 ms | 105.7 ms | 75.1 ms | 1.18× | 1.41× |
| grit_self_properties | 86.2 ms | 95.3 ms | 58.1 ms | 1.48× | 1.64× |

## Inline Rect2, Basis and Vector2 methods, and battle-board's latest version (2026-12-13)

Work since the table above:

- **`Rect2.has_point()`, `Rect2.grow()`, `Basis.scaled()` and
  `Vector2.orthogonal()`** are computed inline, line for line the engine's
  code: game_shape_methods (new: hit tests against grown rectangles, a
  direction turned, a Basis scaled) is 11× faster than the interpreter,
  3.7 to 1.6 ms against the previous build in an interleaved run.
- **battle-board** is measured on its latest version (its copy had been
  taken on 2026-11-29): 5.75× (5.74× on the earlier copy).
  `real_projects_check.py` now sets `gdnc/compile_scripts` off in the
  preset's own line, which the project now writes, and fails if the
  interpreted export holds no GDScript.

Every other benchmark moved between −4.2 % (game_match) and +4.0 %
(typed_builtin), within the spread of the last re-run (−5.6 % to +4.5 %),
on unchanged machine code. Every benchmark stays faster compiled than
interpreted.

## Array and Dictionary reads, range steps and inline utilities (2026-12-13)

Work since the table above: rc4.1 to rc4.3 (see the
[CHANGELOG](../CHANGELOG.md)), then four changes found by auditing the
sieve benchmarks, and one like them:

- **Typed Array elements read into an int, a float, a bool, a vector, a
  Color or another value type** are converted where they are, without a
  Variant copy: game_typed_arrays 0.9 to 0.5 ms (22× to 43× faster than
  the interpreter), grit_particles 2.9 to 2.5 ms; game_typed_paths (new,
  waypoints in an `Array[Vector2]` and tints in an `Array[Color]`) is
  4.6× faster.
- **A range loop whose step is only known at run time**
  (`for i in range(a, b, step)`) tests its end with one comparison, as a
  constant step's does: with the Array reads above, game_sieve_array 65.3
  to 54.6 ms (14× to 17× faster).
- **Utility functions of ints and floats given untyped values**
  (`absi(x)`, `mini(a, b)`, `sqrt(x)`, `floori(x)`...) are computed inline:
  game_untyped_int_utilities (new) is 8.7× faster.
- **Keyed reads into an int, a float, a bool or a value type** convert a
  Dictionary's value where it is found: dict_typed 4.6 to 4.4 ms.
- From rc4.1 to rc4.3, the String loops (game_untyped_packed_loops 42.5
  to 35.7 ms, 1.24× to 1.45×) and String writes into packed arrays.

Other benchmarks moved between −7.4 % (typed_calls) and +5.5 %
(game_script_values, 5.5 to 5.8 ms). Every rise above the spread of the
last re-run (−5.6 % to +4.5 %) was checked: game_script_values,
game_validity and the others whose machine code is unchanged sit at
another offset in the library; untyped_len and
dict_iterate, whose code changed, measured level against the previous
build in an interleaved run (45 runs each). Every benchmark stays faster
compiled than interpreted. Real projects: battle-board 5.74× (5.63×
before).

## A re-run with no change to the code (2026-12-12)

The same build measured again seven hours later; only the documentation
changed between the two runs. Against the table above, compiled times
moved between −5.6 % (game_conversions) and +4.5 %
(game_packed_temporaries, 2.2 to 2.3 ms), the spread one machine gives
from run to run. Every benchmark stays faster compiled than interpreted.
Real projects: battle-board 5.63× (5.64× before).

## Untyped loops, utility functions, `in` and `%`, and a review (2026-12-12)

Since this table, untyped `for` loops over packed arrays, Strings, numbers
and vectors read each element natively; `char()`, `convert()`, `range()`
and `ord()` are called directly; untyped `in` and `%` go straight to the
engine's check and formatter; and a review of the work since 2026-12-09
fixed error paths and the debugger's view (the CHANGELOG lists each).

Against the table above: untyped_len −25 % (2.5× to 3.4× the
interpreter); game_untyped_packed_loops is new. Other rows moved between
−4 % and +7 %. An interleaved A/B of the review's fixes against the build
before them (nine runs) found every benchmark within 3 % except three
whose machine code is byte for byte the same, at a new place in the
library: game_sieve_untyped +5 %, game_strings +4 %, dynamic_calls +3 %
(placement). The rows up by 3–5 % here and within 3 % in that A/B
(game_conversions, grit_collatz_steps and others) moved before the review
or with the machine's speed on the day (dynamic_calls' interpreted time
rose 8 %, with no change to it). The A/B first found the review's fixes
slowing loops that convert untyped values, and coroutines (game_values
+5 %, dict_iterate +6 %, game_typed_loops +7 %, game_coroutines +5 %);
those were fixed before this table. Every benchmark stays faster
compiled than interpreted. Real projects: battle-board 5.64× (5.67×
before).

## Godot 4.8 stable, type inference, native arrays and the matrix (2026-12-11)

Since this table, GDNC targets Godot 4.8 stable; untyped locals whose
every value has one type are compiled as typed (ints, floats and bools,
loop counts, the results of `max()`, `min()`, `clamp()` and `lerp()`,
vectors and other plain values); a typed local Array of bools, ints or
floats that never leaves its function is a native buffer; and
`tools/matrix_check.py`, which times every builtin operation typed and
untyped, found hundreds of operations that are now faster.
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

## len(), stored values, static builtin methods and the debugger (2026-12-10)

Since this table, `len()` reads sizes natively, values stored into untyped
variables and typed constructors skip godot-cpp's engine round trips,
static builtin methods are called through the engine's method pointer,
and compiled code is much faster under the editor's
debugger (debug builds only; release code never calls it). Each was
measured with nine interleaved runs against the build before it; the
details are in the CHANGELOG.

Against the table above, game_untyped_values is 9 % faster (6.4 to
5.8 ms), as the interleaved runs found, and grit_mandelbrot 5 %. Rows that
moved the other way by up to 9 % (game_setters, game_autoloads,
game_spawn) are 2 to 4 ms benchmarks where one table step (0.1 ms) is 3 to
5 %: the interleaved runs flagged none of them but game_autoloads, whose
10 % was code placement (identical machine code in both builds). Every benchmark stays faster compiled than interpreted.

## Coroutine fixes, bridge speed-ups and code placement (2026-12-09 to 2026-12-10)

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

Since then, engine properties of a node with a compiled script, reached
through a variable of its engine class (`body.position`), skip an engine
call: whether the script has `_get` or `_set` is read from its compiled
class, where the engine asked the script instance. game_scripted_props,
a new benchmark of that pattern, is 19 % faster; the other benchmarks
moved −0.4 % overall, none outside its runs' spread (nine interleaved
runs of the runtime from before and after). A first version added a
function ahead of the engine-call helpers, moving them 100 bytes, and
left engine_calls and game_packed_temporaries 6 to 7 % slower with
identical machine code; this one adds no function.

GDNC's runtime functions (bridge/src, not godot-cpp's or the game's) now
start on a 64-byte boundary (`-falign-functions=64`, tools/zig_build.py),
so a change to one no longer moves the others: until then, a function
added to gdnc_instance.cpp or a few bytes more in gdnc_callable.cpp moved
the engine-call and Dictionary helpers after them and made engine_calls
and game_values 5 to 8 % slower with identical machine code. Against the
runtime before, nine interleaved runs: −0.2 % overall, none outside its
runs' spread; the library is 32 KB larger (1.51 to 1.54 MB for
tests/bench). Three layouts that put the game's code ahead of the runtime
(zig's Mach-O linker orders objects by file name), which would also have
kept runtime changes from moving the game's loops, made dict_string_keys,
dict_typed and dict_iterate 6 to 12 % slower each time, with the
functions aligned or not; they were dropped. A runtime change can still
move the game's code after it.

Engine methods that return an object that is not reference-counted
(`get_child()`, `get_parent()`, `get_node()`) store it in their result
without an engine call: the object's ID is read from its memory
(Object::_instance_id, found and checked at start-up) and written with
the pointer, all the engine's constructor does for such an object. A
reference-counted one still goes through the engine. engine_object_calls
is 7.3 % faster; the other benchmarks moved −0.1 % overall, none outside
its runs' spread (nine interleaved runs).

game_sieve, a segmented sieve of Eratosthenes up to 20,000,000 as a user
wrote it to compare GDNC with C++, measured 745.6 ms interpreted and
62.7 ms compiled (11.9×, three runs). Each element read or write keeps
GDScript's bounds check and copy-on-write check, where C++ writes the
byte.

Numeric packed arrays held in untyped variables (`var segment =
PackedByteArray()`) are now read and written natively, as typed ones are;
each element went through the engine before. game_sieve_untyped, the same
sieve without types (to 4,000,000), is 25.5 % faster (117.9 to 87.9 ms);
the other benchmarks moved −0.3 % overall, none outside its runs' spread
(nine interleaved runs). The rest of its time is untyped arithmetic, which
checks types at every operation as GDScript must: typed (game_sieve,
scaled to the same limit), the same sieve runs about seven times as fast.

Since the table above, `len()` reads a String's, Array's, Dictionary's or
packed array's size natively, inline in the compiled code; it called
`size()` by name through the engine. untyped_len (new) went from 205.7 to 19.5 ms
(−90.5 %); the others moved −0.6 % overall, none outside its runs' spread
(nine interleaved runs).

Values stored into untyped variables and constructors followed, found by
`tools/matrix_check.py` (a check generated from the engine's API that
times every operator, method, member, index, constructor and utility
function, untyped and typed, interpreted and compiled): a Vector2, Color
or other value a Variant holds in place is written into it directly, a
Transform2D, Basis, AABB, Transform3D or Projection copied into the one it
already holds, and typed constructors call the engine's constructor
through its pointer. Nine interleaved runs: game_untyped_values −9.0 %,
untyped_logic −2.2 %; game_sieve +8.5 % and game_autoloads +9.8 % are
code placement (their machine code is identical in both builds; game_sieve
moved from 4 to 60 bytes into its 64-byte line); the others +0.5 %
overall. 105 more of the matrix's 3,602 cases are now faster.

Aligning the game's compiled code, so that identical code stops moving
with unrelated changes, was measured and dropped (nine interleaved runs
each against 926e58f): every compiled function on a 64-byte boundary gave
game_sieve back its 8 % but made untyped_len 7.6 % and indexing 4.4 %
slower (+0.5 % overall); every loop start on one (`-falign-loops=64`)
also gave game_sieve 8 % but +0.4 % overall, game_sieve_untyped +3.8 %.
A slowdown whose machine code is identical in both builds is still told
apart by comparing it (the placement proof above).

game_sieve_array and untyped_len were added to the table from a later
nine-run measurement on the same machine (4ba888d plus game_sieve_array);
game_sieve and game_sieve_untyped measured 746.7/62.9 ms and
1145.7/447.3 ms in it, within 1 % and 2 % of the table's.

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

## A second pass over the compiled output (2026-12-06)

A second count of the engine calls and generic paths left in the code
generated for `tests/bench` and for copies of real projects, which first
added benchmarks for the patterns none covered, then one
change per merge, each with a conformance test and an interleaved A/B
against the previous merge (a benchmark slower with the same machine code
is code placement):

- utility functions taking Variants called through their pointer, and
  `max()`, `min()`, `clamp()`, `abs()` and `sign()` of numbers inline
  (game_variant_utilities −83 % over the whole pass);
- awaits without an allocation, and fewer engine calls per await
  (game_await −11 %);
- Variant copies with a plain value inline (game_typed_arrays −37 %);
- literal and typed operands without a godot-cpp Variant (game_match
  −72 %, grit_count_keys −55 %);
- `for` over an untyped value holding an Array, and typed-array elements
  read in place (game_typed_loops −56 %, game_object_calls −37 %);
- arguments lent to compiled functions that never write them, `self`
  passed without a Variant, and chained member reads in place over a line
  and its branches (game_self_args −67 %, game_member_lines −25 %);
- engine methods taking or returning Variants, and with vector, String or
  StringName defaults, called by pointer (engine_variant_args −33 %,
  engine_defaults −9 %);
- untyped values passed to compiled functions, engine properties and
  typed constructors natively (game_untyped_values −57 %);
- members holding objects and typed containers set directly, overridden
  methods called through their native entries, and typed members set by
  name without converting a value of their type (game_setters −55 %);
- lambdas, a script's methods and signals as values, script instances in
  one allocation, and static functions called on a class held in a
  variable (game_callables −35 %, game_instances −9 %,
  game_script_values −16 %).

Two parity fixes came out of it: a RefCounted script's functions now hold
a reference to their object while they run, as the interpreter's do (so
`get_reference_count()` reads the same, and the object outlives a call
that drops its last other reference); and in release builds, a runtime
error that reaches a script's `Logger` no longer leaves the line using an
instance lookup that logger may have made stale.

Not adopted: hinting the fallback of every direct path as unlikely, with
or without dropping the line's lookups there (no gain; game_loops +4.5 %
with the drop), and typed-array results of engine methods by pointer
(`get_children()` +11 %: the pointer call needs an Array built first).

## Faster compiled output (2026-12-05)

A pass over the generated code for places where compiled games could run
faster without behaving differently, counting engine calls in the code
generated for `tests/bench` and copies of battle-board, monsters and tour.
It led to the benchmarks of common patterns none covered (engine methods
returning objects, autoloads, a scripted scene instantiated, typed
literals in a loop, typed loops, utility functions, lambdas, casts,
coroutines, duplicate()), and then, one change per merge, each with a
conformance test and an interleaved A/B: typed literals built in one
container; a class's property list made once; no godot-cpp wrapper for
objects scripts attach to; one engine lookup or none per object check;
typed-array loop elements, packed-array loops and generic loops without
engine calls; String engine properties, Array and Dictionary results of
builtin methods and `as`/`str()` results written straight into their
target; engine methods returning objects called by pointer; engine
properties holding objects, and indexed properties, through their
accessors; `match` on a typed value comparing `typeof()` natively;
autoloads read from a fixed slot; typed-container checks against a cached
example; more utility functions inline; coroutine frames without engine
calls while empty; typed String and packed temporaries moved; calls by
name on compiled objects made directly in release builds; and Dictionary
`size()` and `is_empty()` read natively.

Not adopted: calling GDNC's own Callables directly from `.call()`
(−0.3 % on a lambda microbenchmark, below the 10 % a copy of engine rules
needs: the time left is the validity lookup and the call itself, not the
engine's dispatch).

Code placement: zig's Mach-O linker places objects in the order of their
file names, not of the command line, and `gdnc build` named each object by
a hash that changes with the toolchain, so any toolchain change reordered
a game's code. In an A/B of two toolchains generating identical code,
grit_count_primes moved 3 % and grit_build_text 4–5 %. Objects are named
after their source file now, so only code that changes moves what follows.

Interleaved A/B of all of these changes against the toolchain before them, release
exports, nine runs, compiled medians (changes beyond 3 %):

| Benchmark | Before | After | Change |
| --- | ---: | ---: | ---: |
| game_match | 35.1 ms | 9.5 ms | −73.0 % |
| game_typed_literals | 33.3 ms | 12.8 ms | −61.6 % |
| game_spawn | 8.1 ms | 3.2 ms | −61.1 % |
| game_autoloads | 8.7 ms | 3.6 ms | −58.4 % |
| game_utilities | 7.3 ms | 4.0 ms | −45.0 % |
| game_hierarchy | 13.1 ms | 8.0 ms | −39.2 % |
| game_typed_loops | 9.7 ms | 6.1 ms | −37.5 % |
| dynamic_calls | 5.0 ms | 3.1 ms | −37.3 % |
| game_casts | 6.9 ms | 4.4 ms | −35.9 % |
| engine_object_calls | 8.8 ms | 5.8 ms | −34.1 % |
| game_coroutines | 9.5 ms | 7.0 ms | −26.8 % |
| game_duplicate | 11.5 ms | 8.5 ms | −25.9 % |
| game_strings | 15.5 ms | 11.6 ms | −25.0 % |
| game_names | 10.4 ms | 8.5 ms | −18.8 % |
| dict_typed | 6.3 ms | 5.6 ms | −11.4 % |
| game_ui | 7.7 ms | 6.9 ms | −10.4 % |
| dict_name_keys | 4.9 ms | 4.4 ms | −9.4 % |
| grit_build_text | 11.6 ms | 10.5 ms | −9.2 % |
| game_helpers | 19.5 ms | 18.5 ms | −5.1 % |

Every other benchmark within 3 %; the largest rises, dict_get_default and
grit_count_primes (+2.4 %), are noise: grit_count_primes compiles to the
same release code, and dict_get_default measured +0.1 % in an isolated
eleven-run A/B.

## The runtime's globals read directly (2026-12-02)

`hotpath_check.py`'s first reading of the hot paths found that every read
of a runtime global from inline code (the native layouts' offsets, the
switches that turn them on, `destroy_variant`, `debugger_active`) went
through the GOT: a load of the global's address, then the load of the
value. Apple's linker rewrites such loads within a library; zig's leaves
them in. Declaring the globals hidden makes them one load. Array, packed
array and Dictionary elements, sizes, assignment and clearing get 1 to 6
instructions shorter; of the generated functions in `tests/bench`, 65 get
shorter and none longer. The two struct globals (`instance_lookup`,
`dictionary_layout`) stay as they were: hidden, the compiler computed
their address again for each field, which made assignment 4 instructions
longer. Interleaved A/B against main, release exports, three rounds of
five, compiled medians:

| Benchmark | Before | After | Change |
| --- | ---: | ---: | ---: |
| game_object_calls | 4.80 ms | 4.51 ms | −6.2 % |
| game_helpers | 21.28 ms | 20.08 ms | −5.6 % |
| game_loops | 6.13 ms | 5.83 ms | −4.9 % |
| game_hierarchy | 13.97 ms | 13.31 ms | −4.7 % |
| dict_typed | 6.43 ms | 6.20 ms | −3.6 % |
| dict_get_default | 13.01 ms | 12.54 ms | −3.6 % |
| game_members | 0.69 ms | 0.66 ms | −3.4 % |
| game_strings | 16.00 ms | 15.47 ms | −3.3 % |
| game_validity | 28.23 ms | 27.40 ms | −3.0 % |
| game_names | 10.67 ms | 10.35 ms | −3.0 % |
| grit_node_properties | 23.37 ms | 23.77 ms | +1.7 % |
| grit_spawn_nodes | 15.10 ms | 15.35 ms | +1.6 % |
| dynamic_calls | 4.90 ms | 4.98 ms | +1.6 % |

Every other benchmark within 3 %, most of them faster. The three slower
ones are placement: dynamic_calls compiles to the same machine code, and
grit's `move_nodes` and `spawn_nodes` to 18 and 17 instructions fewer.

## The 1.0 dip, code placement, and a shorter untyped operator (2026-12-02)

The 1.0 re-run's release figures were up to 14 % slower than the ones
before it on tight typed loops. An interleaved A/B of the commit measured
on 2026-12-01 against main showed no difference, and typed_int, collatz,
mandelbrot and game_conversions compile to identical machine code in both:
the machine was slower that day, not the code.

Identical machine code also moves 3 to 5 % between builds, because any
change to the library moves every function after it (code placement:
fetch-block alignment, branch predictor aliasing). Two remedies were tried
and not adopted. Aligning functions and loops to 64 bytes
(`-falign-functions=64 -falign-loops=64`) made dict_typed 4.8 % and
grit_particles 5.9 % slower. An A/B tool that rebuilds each side with
several shuffled layouts and compares the spread failed its A/A calibration:
the machine's own drift between invocations (8 to 21 %) was larger than
the effects it was to measure.

Reading the machine code found one real cost: since the per-place record
(below), every untyped `+`, `-`, `*`, comparison or equality spent six
instructions on it after the first run (a load, then packing and comparing
both operand types). Only `in`, `%`, `/` and the shifts depend on the
recorded types; the others need only whether the place has run, so they
now load the record and test it for zero: three instructions. Interleaved
A/B against main, release exports, three rounds of five, compiled medians:

| Benchmark | Before | After | Change |
| --- | ---: | ---: | ---: |
| untyped_containers | 20.12 ms | 19.95 ms | −0.9 % |
| game_helpers | 20.13 ms | 21.54 ms | +7.0 % |
| game_hierarchy | 13.26 ms | 14.03 ms | +5.8 % |
| game_object_calls | 4.58 ms | 4.83 ms | +5.6 % |
| grit_build_text | 11.74 ms | 12.21 ms | +4.0 % |
| dict_get_default | 12.75 ms | 13.22 ms | +3.7 % |
| game_validity | 27.43 ms | 28.35 ms | +3.4 % |
| game_values | 5.35 ms | 5.51 ms | +3.0 % |

Every other benchmark within 2.5 %. The timings cannot show the change:
every benchmark above but game_helpers compiles to the same machine code
before and after (compared function by function), so their moves are
placement. In game_helpers the compiler had already shortened its one
untyped operator to three instructions, with a branch taken each time;
now the same three fall through, and the rest of its changes are register
choices. Since then `tools/hotpath_check.py`, in the quick regression,
compares the machine code of the runtime's inline fast paths with a
reviewed copy, so that an added instruction is seen and justified whatever
the timings show.

## Untyped operators follow the interpreter's record per place (2026-12-02)

Untyped operators now keep, per place in the code, the operand types of
their first run, as the interpreter's `OPCODE_OPERATOR` does, so that edge
cases behave as interpreted (division by zero, `%` formatting errors and
invalid operands after the types changed, mostly in release builds;
docs/UPGRADING.md, "Untyped operators"). Each untyped operator reads its
place's record: one load and compare, the operator itself folded at the
call site. Interleaved A/B against the previous main, release exports, six
rounds each, compiled medians:

| Benchmark | Before | After | Change |
| --- | ---: | ---: | ---: |
| signal_dispatch | 17.25 ms | 16.55 ms | −4.1 % |
| game_helpers | 20.40 ms | 19.75 ms | −3.2 % |
| game_match | 35.85 ms | 34.80 ms | −2.9 % |
| grit_node_properties | 23.45 ms | 24.05 ms | +2.6 % |
| game_names | 10.25 ms | 10.70 ms | +4.4 % |

Every other benchmark within 2 %. The trade-off: game_names compares an
untyped value that alternates between a String and a StringName, so its
place's types keep changing. The first version took every such run out of
line (+8 %, and +7 % for game_strings); keeping `evaluate()` inline for the
operators where the interpreter's two evaluators agree (all but `in`, `%`,
`/` and the shifts) brought game_strings back and game_names to +4.4 %.
What remains is the record itself, which the fidelity fix needs: whether a
failing place ever ran with valid operands decides, in a release build,
between stopping and going on. Compiled game_names stays 2.6× faster than
interpreted.

## Script hooks, Dictionary writes, engine messages (2026-12-01)

A third review of the whole code base. What changed for speed and
behaviour:

- **A script's `_get`, `_set` and `_get_property_list`** are called level
  by level through the script's inheritance chain, as GDScript's instance
  does, and `_property_can_revert`/`_property_get_revert` only through
  those hooks. A name that no compiled class declares is looked up
  directly, without first asking the compiled script for it.
- **Dictionary writes to a key that is already there** change the value
  in the engine's memory (`dictionary_overwrite()`, checked at start-up
  against the engine's own writes); read-only and typed dictionaries
  whose value would need converting still go through the engine.
- **Engine messages** (`ERROR:` lines) are now compared by the
  conformance suite, which found eight places where compiled code printed
  different ones: six now match, and two are engine limits, listed in
  docs/debugging.md.
- `wrapi()` with bounds far apart wraps as the engine does; an int
  divided by a constant other than zero skips the zero check.

script_engine_props (new) reads and writes an engine property by name on
an object with a compiled script. This batch made it faster (22.0 ms
compiled before it).

Interleaved A/B, release exports, compiled (two alternating rounds of
three runs each; benchmarks that moved by more than 5%):

| Benchmark | Before | After | Change |
| --- | ---: | ---: | ---: |
| grit_count_keys | 39.7 ms | 29.4 ms | −26% |
| untyped_logic | 38.4 ms | 29.2 ms | −24% |
| dict_name_keys | 6.1 ms | 4.8 ms | −21% |
| script_engine_props | 22.0 ms | 17.4 ms | −21% |
| dict_string_keys | 8.0 ms | 6.8 ms | −15% |
| game_strings | 17.5 ms | 15.1 ms | −13% |
| dict_typed | 7.3 ms | 6.4 ms | −12% |
| game_grid | 0.7 ms | 0.9 ms | +29% |

game_grid's generated code is the same as before apart from a division
check the C++ compiler already removed, and the one changed helper it
calls (`wrapi()`) compiles to the same instructions before and after: the
0.2 ms is where the code is placed in the library. Every other benchmark
moved by less than 5%.

Real projects: battle-board 4.42× (4.44× before), monsters 1.45× (1.51×;
its measure is noisy).

## Nulls, String keys, untyped containers, await (2026-12-01)

A second review of the whole code base, for code smells, bugs and the speed
of the generated code. What changed:

- **`x == null` and `x != null`** are answered in place
  (`gdnc::is_null()`): the engine has an evaluator for every type against
  nil, so the comparison never fails. Each one built a `Variant()` through
  godot-cpp (an engine call to make it and another to destroy it) and then
  asked the engine to compare; it was the most common generic comparison
  in the real projects' generated code. A null passed as a value (an
  argument, a `get()` default) is read in place too.
- **Dictionary reads with String keys** find the entry in the engine's
  memory, as int and StringName keys already did, hashing as
  `String::hash()` does (copied rule, checked by `tools/mirror_check.py`).
  String keys are the most common in games (save data, JSON, inventories).
- **Untyped values**: `a[i]` with an untyped index on an Array is read and
  written natively, as the engine's `Variant::get()` and `set()` route an
  int index to the indexed access GDNC already did natively; `get()` and
  `has()` called on an untyped value that holds a Dictionary read it
  natively instead of calling by name; a Variant converted to int, float,
  bool or a value type is read in place when it holds that type
  (game_values reads typed values out of untyped containers).
- **`await`** reports the interpreter's errors: a freed object stops the
  function with "Trying to await on a freed object.", and a signal whose
  object was freed reports the connect error and leaves the function
  suspended (compiled code had printed another message and gone on). The
  state of an interpreted coroutine (a mod's) is awaited until it
  completes, where it had been the result at once. Awaits no longer give
  the awaited object a godot-cpp wrapper, which slowed its reference
  counting from then on.

untyped_containers (new) is untyped code on containers: an Array indexed
by an untyped value, `get()` and `has()` of String keys through an
untyped value, values compared with null. This batch made it faster
(36.9 ms compiled before it).

Interleaved A/B, release exports, compiled (three alternating rounds of
three runs each, medians; benchmarks that moved by more than 3%):

| Benchmark | Before | After | Change |
| --- | ---: | ---: | ---: |
| untyped_containers | 36.9 ms | 19.6 ms | −47% |
| game_values | 8.7 ms | 5.4 ms | −38% |
| dict_typed | 10.4 ms | 7.2 ms | −31% |
| dict_string_keys | 11.1 ms | 7.7 ms | −31% |
| untyped_logic | 53.6 ms | 37.6 ms | −30% |
| game_hierarchy | 16.9 ms | 13.2 ms | −22% |
| dict_iterate | 5.5 ms | 5.1 ms | −7% |
| dict_name_keys | 6.2 ms | 5.8 ms | −6% |
| game_helpers | 20.7 ms | 19.6 ms | −5% |
| game_strings | 18.2 ms | 17.6 ms | −3% |
| grit_count_primes | 4.9 ms | 5.1 ms | +4% |

The first version of the String key lookup was inline, as the int and
StringName ones are; the A/B caught it costing indexing 9% (5.8 against
6.3 ms), game_typed_arrays 16%, grit_particles 8% and dict_get_default
10%, none of which use String keys: every lookup site carried a third
copy of the lookup, and the int paths that share it (`get_indexed()`)
compiled worse. The String parts are out of line now
(`dictionary_string_element()`), and those four are back to before.
grit_count_primes (4.9 against 5.1 ms) and grit_particles (0–3%) are
generated as exactly the same code as before, so this is where code is
placed in the library; they moved the other way between the A/B runs.
Every other benchmark moved by less than 3%.

Real projects: battle-board 4.44× (4.39× before; the matches are seeded),
monsters 1.51× (1.50×).

## Undefined behaviour, conditions, defaults, a slow hierarchy (2026-12-01)

A review of the whole code base. What changed in the generated code
and the runtime:

- **Shifts and float-to-int conversions** whose result C++ leaves
  undefined (a shift count outside 0–63; NaN, infinities or |x| >= 2^63
  converted to int) give the engine's result. clang had folded such
  values, once it could see them, into garbage (`1 << 64` as 8696922496,
  where the engine gives 1). On 64-bit ARM and x86 the conversion is the
  instruction the engine's own cast compiles to (defined for every value
  as an intrinsic); 32-bit targets check the range and ask the engine
  outside it. `int()` of an untyped value holding a float was the same
  undefined cast, and converts the same way now.
- **Conditions and `not`** read nil, bool, int, float and objects in
  place, as the engine's `booleanize()` and `OP_NOT` evaluators do
  (copied rules, checked by `tools/mirror_check.py`), where they called
  the engine through godot-cpp.
- **A class's base** is linked once at start-up, where each `is`, typed
  check and method lookup through a hierarchy looked it up by path:
  game_hierarchy (new) is faster for it (40.3 ms compiled before).
- **`Dictionary.get(key, default)`** with an empty Array or Dictionary as
  the default builds it only when the key is missing.
- **Empty constructors** (`PackedStringArray()`, `String()`,
  `Array()`...) into an untyped variable construct in place; **typed assignments** from a temporary
  the next op clears move it instead of copying it (an engine call each
  for a container or an object). Objects are freed exactly when the
  interpreter frees them: the conformance tests compare leak reports and
  the order of `NOTIFICATION_PREDELETE`.

Interleaved A/B, release exports, compiled (twelve alternating runs of
each app, medians; benchmarks that moved by more than 3%):

| Benchmark | Before | After | Change |
| --- | ---: | ---: | ---: |
| game_hierarchy | 39.7 ms | 16.9 ms | −57% |
| dict_get_default | 21.8 ms | 12.6 ms | −42% |
| game_names | 12.1 ms | 10.1 ms | −17% |
| game_match | 38.0 ms | 34.9 ms | −8% |
| dict_string_keys | 11.6 ms | 10.9 ms | −6% |
| game_values | 8.9 ms | 8.7 ms | −3% |

game_names and game_match gain from the conditions (restoring the
engine call in a test build gave both back), game_values from the moves.

The first version of the conversion checked int's range before a plain
cast; the A/B caught it costing game_grid 11% (697 against 776 µs) and
grit_particles 4%, where on ARM `int64_t(std::floor(x))` had been the one
instruction `fcvtms`. The conversion is now that instruction again
(`vcvtmd_s64_f64()` and the others), and grit_particles is back to
before. game_grid (2–3%), game_helpers (1.5–3%) and dynamic_calls
(0–4% across runs) stay within that much of before: game_grid's loop is the same
instructions as before, and two test builds that differ only outside it
were 1.7% apart, so this is where code is placed in the library, not code
that got slower. Every other benchmark moved by less than 2%.

Release exports elsewhere: the export no longer deletes a folder the
project's `.gdextension` names as its library unless it is a library
bundle (`.framework`, `.xcframework`), and a toolchain download cut off
mid-way fails with that message instead of a damaged archive. Real
projects: battle-board 4.39× (4.14× before; the matches are seeded),
monsters 1.50× (1.47×).

## Review fixes, and a slowdown found and recovered (2026-12-01)

Objects that compiled code only inspects (`is_instance_valid()`,
`get_class()`/`is_class()`, `call()`/`callv()`, `is_instance_of()`) no
longer get a godot-cpp wrapper, and `is_instance_of()` with a project
script is answered natively, as `is` is: game_validity (new) went from
165.3 ms to 28.5 ms compiled (interpreted 59.3 ms).

Comparing the published figures (measured 2026-11-30 07:53) with the
code of the day found a real slowdown: since release builds go on after
a runtime error as Godot's release interpreter does, each error call
returns into the loop, and clang kept its spills on the hot path
(interleaved A/B against the code before that change: game_packed
+15.8%, game_typed_arrays +11.6%, game_strings +6.1%, grit_particles
+5.6%, indexing +5.2%). Error reporters and message builders are now
marked cold:

| Benchmark | Before (compiled) | After (compiled) |
| --- | ---: | ---: |
| indexing | 6.3 ms | 5.8 ms |
| game_typed_arrays | 4.7 ms | 4.3 ms |
| grit_particles | 3.7 ms | 3.6 ms |

Everything else moved by less than ±2.2%. game_packed stays at about
2 ms (1.9 ms before): the release result of a modulo by zero still has
to be produced, and it is 9.5× the interpreter. The same comparison
showed the published figures had been about 5% faster on loops no
change touched (typed_int 3.7 vs 3.9 ms, grit_collatz_steps 25.7 vs
27.5 ms, identical code): the machine's state moves results that much,
so the latest figures above were measured after a restart, on an idle
machine. Real projects did not change: battle-board 4.14×, monsters
1.47×.

## Open-source projects, Godot's benchmarks, and what they led to (2026-11-30)

Seven open-source projects were added to the corpus check
(`tools/corpus_check.py`, run compiled and interpreted, output compared):
Pixelorama, material-maker, dialogic, beehave, godot-open-rpg,
godot-constraint-solving and Godot's own benchmark project. They found
behaviour that differed from the interpreter, now fixed with
conformance tests:

- A coroutine waiting on a signal resumed after its instance was freed;
  pending coroutines are now cleared when the instance goes, as
  GDScript's are, with the interpreter's message.
- `super.f()` where no base script defines `f` now calls the engine
  method (and `super._init()` does nothing), as GDScript does.
- Static initialisation and script loading are safe when scripts are
  loaded from several threads.
- Properties of a script object (`resource_path`, `source_code`) are
  read through the Script, as GDScript does.
- Exports list each compiled script as `x.gd.remap`, as GDScript's
  export does, so games that list their scripts with DirAccess (test
  runners, benchmark lists, mod loaders) find them.

`tools/godot_benchmarks.py` runs the GDScript, core and maths
benchmarks of Godot's benchmark project, written by Godot's developers
and not for GDNC, in release exports. The work below made 56 of them
faster. Those that gain least (String concatenation, `format()` on a
constant, `humanize_size()`) spend almost all their time in the engine's
String work.

What changed, with battle-board's balance matches (release, compiled,
median of 5; interpreted 33.9 s):

| Change | battle-board |
| --- | ---: |
| Before | 9.35 s |
| Objects made with the engine's constructor directly (`Class.new()`, script instances) | 9.25 s |
| `x in array` for ints, bools and integer vectors compared in the engine's memory | 8.75 s |
| Typed Arrays of script objects checked without godot-cpp's wrapper lookup | 8.50 s |
| Constants read in place, singletons looked up once per call site, lambdas called without copying arguments, `[]`/`{}` and literals built in their target, Strings assigned or joined without copies | 8.17 s |

Overall 3.65× became 4.14×. `x in array` and the typed Array check read
engine memory or bind an engine virtual by hand: each checks at start-up
and falls back to the engine, `tools/mirror_check.py` compares the
copied rules with the engine's source, and docs/UPGRADING.md lists them.

## Grit's benchmarks, and what they led to (2026-11-30)

[Grit](https://github.com/DasDarki/grit), another GDScript-to-C++
compiler, publishes ten benchmarks. They are now in `tests/bench`
unchanged (`grit_compute.gd`, `grit_simulation.gd`, with Grit's inputs),
and five new ones cover Dictionaries and user-interface text. Where
GDNC gained least, the generated code changed; each change was merged
after an interleaved A/B (release exports):

| Change | Benchmark | Before | After |
| --- | --- | ---: | ---: |
| `str()` with several arguments joined directly, not through the engine's vararg call | grit_build_text | 0.61× | 1.05× |
| Objects passed to engine methods by pointer (the Variant call where the object is freed) | grit_spawn_nodes | 0.97× | 1.03× |
| Dictionary reads (`get`, `has`, `[]`) with int and StringName keys done natively, keys and defaults not made into Variants through the engine | grit_count_keys | 1.00× | 1.28× |
| | dict_name_keys | 0.93× | 1.17× |
| Dictionaries iterated natively | dict_iterate | 0.91× | 1.19× |
| Array element writes done natively where `Array::set()` would write in place | grit_particles | 10.0 ms | 3.6 ms |
| | indexing | 9.5 ms | 5.8 ms |
| | game_typed_arrays | 6.2 ms | 4.2 ms |
| A property read then written on the same object in one line checks the object once | grit_node_properties | 25.8 ms | 23.4 ms |

Speed-ups are compiled against interpreted; times are compiled. The
Dictionary reads and Array writes read engine memory: each checks the
engine's layout at start-up and falls back to the engine if it differs,
and `tools/mirror_check.py` compares the copied lookup rules with the
engine's source (see docs/UPGRADING.md). A String key that equals a
StringName key is left to the engine, which treats them as the same key.

Compared with Grit's published compiled times (GDNC's measured on
2026-11-30, and again on 2026-12-01 after the review's fixes, below):

| Benchmark | GDNC 2026-11-30 | GDNC 2026-12-01 | Grit compiled |
| --- | ---: | ---: | ---: |
| sum_to | < 0.1 ms | < 0.1 ms | 4.0 ms |
| collatz_steps | 26.9 ms | 25.0 ms | 27.8 ms |
| count_primes | 5.0 ms | 4.6 ms | 10.3 ms |
| mandelbrot | 9.1 ms | 8.9 ms | 9.8 ms |
| particles | 3.6 ms | 3.5 ms | 7.5 ms |
| count_keys | 37.8 ms | 38.4 ms | 42.8 ms |
| build_text | 12.2 ms | 11.9 ms | 20.2 ms |
| spawn_nodes | 15.3 ms | 15.3 ms | 21.6 ms |
| node_properties | 23.4 ms | 23.8 ms | 26.5 ms |
| self_properties | 19.2 ms | 19.0 ms | 21.8 ms |

The 2026-12-01 column moved within the machine's own variation: no fix
since targets these benchmarks, and interleaved A/B runs of the code
before and after them put every Grit benchmark within ±1.5%
(collatz_steps and count_primes measured 25.0 and 4.6 ms on 2026-12-01
both before and after).

This is a rough comparison, not a like-for-like one: the machines differ
(GDNC's on an Apple M4, whose faster interpreter makes GDNC's speed-up
ratios smaller than Grit's on the same code), and Grit patches the
engine, builds its own export templates, supports Linux and Windows
only, and falls back to the interpreter function by function where GDNC
compiles everything. GDNC keeps integer overflow wrapping, division
checks and bit-identical floating point (no fused multiply-add);
measured against these benchmarks, the first two cost nothing
measurable.

## More generated-code speed-ups (2026-11-29)

Nine changes to the generated code and the runtime, each merged on its own
after an interleaved A/B against the code before it (medians of three
rounds, release exports; changes under the ±5% noise are not listed):

| Change | Benchmark | Before (compiled) | After (compiled) |
| --- | --- | ---: | ---: |
| Values inside Variants read in place, not through godot-cpp's engine getter | indexing | 15.6 ms | 14.4 ms |
| Packed arrays' elements and sizes, and Strings' lengths, read natively | game_packed (new) | 8.9 ms | 1.9 ms |
| | indexing | 14.4 ms | 9.2 ms |
| String and StringName `==`/`!=` compared natively | game_names (new) | 14.7 ms | 13.4 ms |
| A script's own signals emitted without building a Signal | signal_dispatch | 23.3 ms | 16.7 ms |
| Untyped `int()`, `float()`, `bool()` without the engine's constructor | game_strings | 22.7 ms | 19.5 ms |
| Integer-vector, transform and colour operators inline (godot-cpp's code is the engine's) | game_vectors (new) | 4.8 ms | 3.9 ms |
| | game_grid | 1.0 ms | 0.7 ms |
| More vector, Rect2 and AABB methods inline (`normalized`, `distance_to`, `lerp`, ...) | game_vectors | 3.9 ms | 1.6 ms |
| Strings, Arrays and other heap values passed to engine methods and properties by pointer | game_ui (new) | 9.7 ms | 8.1 ms |

Engine methods called with arguments left to their defaults now pass the
defaults themselves and take the pointer call: in the real projects, the
calls made by name fell from 1289 to 1085 (battle-board) and from 2452
to 2057 (monsters). Passing heap values by pointer moved another 330 and
495 calls off the Variant path.

What reads engine memory or copies engine code is listed in
`tools/mirror_check.py`, which compares each copied piece with the
engine's source on every upgrade, and each native path checks the
engine's layout at start-up and falls back to the engine if it differs
(see docs/UPGRADING.md). The full regression now runs the conformance
suite on 32-bit Linux as well, which found two layout probes that had
never matched there (now fixed), and that the engine's arm32 build
computes the vectors' `cross()` and `Vector4.clamp()` differently from
the same source; those stay on the engine's call.

Not done, on purpose: `sin`/`cos` maths inline (`rotated()`), whose
results depend on the C library; `x in Array`; Objects passed by pointer
(null and freed objects are handled differently by the pointer call).

## Object creation and engine calls (2026-11-29)

`Script.new()` of a compiled script made a godot-cpp `Ref` around the
script for the call (two engine calls), built the engine base class's
StringName from its name each time (a lookup in the engine's name table,
under its lock), and copied the new object into the result (two more).
The base name is now made once per class, the script passes as a pointer
(the instance still keeps its one reference) and the result moves. An
engine method called with Variant arguments compared the method's name
with `call` and `callv` on every call (a script's static function can
answer those); it is now decided once per call site, as the method bind is.

| Benchmark | Before (compiled) | After (compiled) | Interpreted |
| --- | ---: | ---: | ---: |
| game_copies | 2.5 ms (1.8×) | 2.2 ms (2.1×) | 4.5 ms |

Not adopted: `-fno-math-errno`, which lets the compiler drop the `errno`
handling around calls such as `sqrt()` without changing any result,
measured the same on every benchmark (interleaved A/B, two rounds).

## One instance lookup per line (2026-11-29)

Each direct member access of a project object (`p.health`) first finds
the object's compiled instance (`gdnc::compiled_self()`: about six memory
reads and their checks). Several accesses of the same variable on one line
now share one lookup, while nothing in between can run other code: the
emitter forgets it after any call, any Variant store (releasing a value
may free an object and run its code), any control flow and at the next
line (the debugger may stop there), and reads it again after an access
that went by name. Not in coroutines.

| Benchmark | Before (compiled) | After (compiled) | Interpreted |
| --- | ---: | ---: | ---: |
| game_members | 1.0 ms (8.6×) | 0.7 ms (12.3×) | 8.6 ms |

In the real projects' code, 607 of 9,297 direct member accesses reuse a
lookup (most accesses are one to a line, or separated by calls), so expect
little there. Interleaved A/B runs: the other benchmarks measured the same
within the spread code placement gives them.

## Not adopted: one compile unit for release builds (2026-11-29)

Compiling all of a project's generated C++ as one unit would let the
compiler inline calls between scripts. On battle-board's release export
the balance matches took 10.15 s against 10.16 s compiled file by file
(medians of five), while the one unit took 80 s to compile on one core
against 34 s for the files in parallel. Cross-script calls already go
straight to native entry points, so there was nothing left for inlining to
win.

## More inline utilities (2026-11-29)

`floori()`, `ceili()`, `roundi()`, `posmod()`, `fposmod()`, `wrapi()`,
`lerpf()`, `inverse_lerp()`, `remap()` and `move_toward()` with arguments
of exactly their types are computed inline, as the engine's code computes
them (rounding and the remainder are exact, so every platform gets the
engine's result; the rest is plain arithmetic, rounded step by step as in
the engine). `posmod()` by zero still calls the engine, for its error.
The component-wise `min()`, `max()`, `minf()`, `maxf()`, `mini()`,
`maxi()`, `abs()` and `sign()` of Vector2, Vector2i, Vector3 and Vector3i
are godot-cpp's, whose code for them is the engine's.

| Benchmark | Before (compiled) | After (compiled) | Interpreted |
| --- | ---: | ---: | ---: |
| game_grid (new) | 4.0 ms (4.9×) | 1.0 ms (19.9×) | 19.7 ms |

Interleaved A/B runs: the other benchmarks measured the same within the
spread code placement gives them.

## Strings, StringNames, NodePaths and packed arrays (2026-11-29)

Compiled code counted references itself for objects, Arrays and
Dictionaries, but every copy and destruction of a String, StringName,
NodePath or packed array was an engine call. These count the same way in
the engine (a SafeRefCount in the data the Variant points to; for a
String, a 64-bit count in the header before its characters): a copy takes
a reference unless the count is 0, a destruction releases one and frees
the data at 0. Compiled code now does both itself while the count stays
above 1, as for containers; the engine still frees. At start-up the bridge
finds each count by making copies through the engine and watching which
word follows them (and how far a packed array's count sits after its
vtable pointer), so a different layout leaves these types to the engine
rather than miscounting them.

`game_strings` (new) copies names, states and packed arrays between
variables, typed arrays and a dictionary.

| Benchmark | Before (compiled) | After (compiled) | Interpreted |
| --- | ---: | ---: | ---: |
| game_strings | 30.4 ms (0.82×) | 23.4 ms (1.07×) | 25.0 ms |
| game_values | 11.2 ms | 10.2 ms | 22.5 ms |
| game_helpers | 23.0 ms | 21.4 ms | 130.3 ms |
| engine_calls | 7.5 ms | 7.8 ms | 9.3 ms |

Interleaved A/B runs (three rounds each way) agree. The trade-off:
`engine_calls`, whose loop is two engine method calls and copies nothing,
measured about 4% slower in every round. It moved with where its loop sits
in the generated code (inline copy code earlier in the function changed
size), not with anything it runs: across five versions of this change,
other small benchmarks gained or lost up to 9% the same way until each was
traced. Two such causes are fixed in the version kept: release() calls the
engine's destroy through a function pointer, as before (a direct call
there changed how the compiler inlines every copy), and the new functions
sit at the end of `gdnc_runtime.cpp`, after the ones compiled code calls.
Loop and function alignment flags did not remove the effect.

## Variables by name (2026-11-29)

A script variable read or set by name (an untyped value's `p.health`,
`get()`, `set()`, the inspector) went through the engine to the bridge's
descriptor, which returned a godot-cpp Variant by value: about three
engine calls to create, copy and destroy it, and a setter converted
through another. `game_untyped_members` (new) measures it. Now:

- the descriptor's get and set write the engine's Variant in place, and a
  value that already has the variable's type is stored as it is;
- compiled code that reads or sets a name on a value holding a compiled
  object asks the object's script instance directly, which is what
  `Object::get()` and `Object::set()` ask first; anything else (a
  constant, a signal, an engine property, `_get()`/`_set()`, a freed
  object, a value with no conversion) still goes through the engine.

| Benchmark | Before (compiled) | After (compiled) | Interpreted |
| --- | ---: | ---: | ---: |
| game_untyped_members | 30.1 ms (0.88×) | 14.1 ms (1.89×) | 26.6 ms |

Interleaved A/B runs agree; the other benchmarks measured the same in
both builds.

## Calls with any argument types (2026-11-29)

Compiled functions called each other directly, but only a function whose
parameters and result were all ints, floats or bools had a native entry
point. Any other call (a `Vector2i`, a String, an object of the project's
own classes, a typed array) built an argument array of Variants, and the
callee checked each argument, copied it, and returned through a Variant.
Now every function except coroutines, lambdas and ones with a rest
parameter has a native entry point:

- math types (Vector2, Color, Transform3D...) pass and return as plain
  values; other values pass in a Variant the callee owns for the call, so
  the caller's copy replaces the callee's (a temporary moves there);
- an argument whose static type is the parameter's needs no check; an
  object argument keeps its check (it may have been freed), and one that
  fails takes the checked call, which reports the same error as the
  interpreter; arguments of other types take the checked call too;
- functions with default arguments get the argument count, and their
  defaults run as in the checked call;
- a returned local, temporary or parameter moves to the result instead of
  being copied and then destroyed.

`game_helpers` (new) calls small helpers with such parameters. Interleaved
A/B runs (three rounds each way) agree with the table; the other benchmarks
measured the same in both builds.

| Benchmark | Before (compiled) | After (compiled) | Interpreted |
| --- | ---: | ---: | ---: |
| game_helpers | 51.8 ms (2.50×) | 23.3 ms (5.59×) | 130.1 ms |
| game_object_calls | 8.9 ms (3.62×) | 4.4 ms (7.29×) | 32.5 ms |

Across battle-board and monsters, compiled calls with Variant arguments
went from 14,230 to 245 (`tools/census.py`); 21,847 now use a native entry
point.

## Output fast paths (2026-11-29)

A look through the generated C++ for battle-board and the bench found common,
fully typed GDScript still taking engine calls. Two new benchmarks cover
them, and both are now much faster:

- `game_match`: a state machine. `match` compares each pattern's
  `typeof()` and value and joins the results with `and`/`or`; compiled code
  called `typeof()` through the engine and evaluated `and`, `or` and the
  bool `==` through the engine's generic evaluator. Now native, with the
  int bit operators (`& | ^ ~ << >>`), `not` of ints and floats and unary
  `+`, all as the interpreter's validated evaluators compute them.
- `game_values`: `Vector2(x, y)`, `Vector3i(...)`, `Color(r, g, b)` and the
  other constructors from components went through the engine's generic
  constructor with a Variant per argument; they are now the C++ constructor,
  with the engine's casts (an int for a float component through `double`).
  Typed variables and parameters set from untyped values
  (`var d: Dictionary = row["cells"]`) checked and converted through about
  six engine calls even when the value already had the type; now none.
  `Array.size()` and `is_empty()` read the size in place.

Also: the check run on every copy of an object held once (the engine runs
no callbacks for it) is inline rather than a call; `for p in pieces` copies
each element so.

| Benchmark | Before (compiled) | After (compiled) | Interpreted |
| --- | ---: | ---: | ---: |
| game_match | 144.5 ms (0.38×) | 40.3 ms (1.39×) | 55.9 ms |
| game_values | 28.2 ms (0.80×) | 11.4 ms (2.00×) | 22.8 ms |
| game_loops | 9.8 ms | 6.5 ms | 24.9 ms |

The other benchmarks are unchanged within noise. untyped_logic and
signal_dispatch measured up to 3% slower in some runs, but an interleaved
A/B run (inline check against a call, four times nine runs) put both
builds at the same times, so the spread is the machine, not the change.

In battle-board's generated code (`tools/census.py` and engine-call
patterns): generic constructors 826 → 296 (the rest are conversions of
untyped values and other overloads), generic operators 1807 → 1473, type
checks through the engine 1323 → 0, `typeof()` through the engine 90 → 0,
`Array.size()`/`is_empty()` through the engine 250 → 0.

## Real game code (2026-11-28): the generic paths

Every benchmark beat the interpreter (release exports, below), yet a real game's board AI
(battle-board, a turn-based strategy game, timed in release exports by
`tools/real_projects_check.py`) gained far less than they did. The
benchmarks each exercised one feature in isolation; game code mixes
script-typed objects, inner classes, untyped containers and copies, and
there the generated code fell back to generic paths: member access and
calls by name (`get_named`, `callp`), Variant iteration, indexing,
operators and constructors (`iter_init`, `get_indexed`, `evaluate`,
`construct`), and Variant copies and destroys. Each is a call from the
extension into the engine, which costs more than the same operation inside
the interpreter. godot-cpp's `~Variant()` always calls `variant_destroy`,
and `clear()` makes two calls.

`tools/census.py` counts the generic operations in generated code. Over two
games, `tests/projects/tour` and Godot's 131 demo projects, from most to
fewest: calls to compiled functions with Variant arguments (14.8k),
properties by name (11.8k), engine calls with Variant arguments (9.9k),
calls by name (5.0k), Variant operators (3.8k), Variant `for` loops (3.4k),
Variant indexing (2.8k), Variant constructors (2.7k), object creation
(0.8k). The `game_*` benchmarks reproduce these patterns.

Fixes so far, with the board AI's speed-up after each:

| Change | Board AI |
| --- | ---: |
| (before) | 0.81× |
| Members of script-typed values read in the instance's storage | 0.99× |
| Typed `for` loops, native `int()`/`float()`/`bool()`, cheaper instance lookup | 1.43× |
| Cheaper object creation, script type checks and typed containers | 1.52× |
| Variants moved instead of copied when discarded next, and reference counting done natively while the engine would do nothing else | 1.68× |
| Arrays and Dictionaries reference-counted natively; Array elements read in place (indexing, `for`) | 1.89× |
| No godot-cpp wrapper per object (each one made the engine call back on every reference count change from 1 to 2), and those changes made natively | 2.32× |
| String, StringName and NodePath constants read in place as Variants; untyped int and float operators computed natively; engine calls on `self` without a Variant of it | 2.38× |
| Fields of value types (`v.x`, `c.r`, `r.position`) read and written directly; the script instance found inline | 2.47× |
| `absi()`, `maxf()`, `clampi()` and the other one-comparison utilities computed inline; embedded constants cached per use site | 2.64× |
| Methods with Variant parameters (`dictionary.get(key, default)`, `array.has(value)`) called through the engine's method pointer | 2.88× |
| Operators on typed Strings, Arrays and Dictionaries (`square in SQUARES`) through the engine's validated evaluator | 2.96× |

The whole seeded match (board AI, fight AI and fight simulation) went from
0.81× to 2.89× the interpreter's speed, the fight AI and simulation to
about 2×. Every step mirrors a named engine routine: where it reads the
engine's memory (reference counts, Array storage, an object's script
instance), the layout is found and checked against the engine's own
answers at startup, and the engine's path is used if anything differs
(`--verbose` prints which: "GDNC: native ..."). Each has a conformance
test in `tests/conformance/gdnc/`.

What is left in a profile is spread thinly: object creation (the engine's
`ClassDB.instantiate`, which no other GDExtension call reproduces
exactly), the release of objects and containers, and Variant copies the
language requires.

Measuring a real game, learned the hard way:

- Release export templates refuse a scene or script path on the command
  line: add a user argument (`-- --bench-...`) that the game's first scene
  handles.
- Release builds flush stdout only at exit, so wait rather than poll the
  log.
- `Performance.TIME_PROCESS` is the slowest frame of each second, and games
  often cap their frame rate, so it hides AI cost. Time the work itself
  (here, seeded computer-against-computer matches).
- Keep hot runtime helpers inline: an out-of-line godot-cpp call in
  `gdnc::assign()` cost 10% of `untyped_logic`. But keep their rare paths
  out of line: an inline engine fallback in `gdnc::evaluate()` made the
  board AI 1% slower through code size alone.
- Any godot-cpp wrapper of an object (`get_validated_object()`, an
  `Object *` conversion) makes the engine call back into the extension,
  under a lock, on every later reference count change from 1 to 2. One
  benchmark can make another look slow by giving its objects wrappers.
- Start a macOS program from outside protected folders (~/Desktop,
  ~/Documents): otherwise macOS may hold it for a permission prompt, which
  looks like a hang.

## Release exports, the baseline (2026-11-27)

What players run: `python3 tools/bench.py` exports the project
for macOS in release twice, interpreted (stock release template) and
compiled (the GDNC export plugin), and runs each app five times. Earlier
measurements ran in the editor binary, a debug engine.

Before any of this work's optimisations:

| Benchmark | Interpreted | Compiled | Speed-up |
| --- | ---: | ---: | ---: |
| typed_int | 62.6 ms | 5.0 ms | 12.61× |
| typed_float | 41.4 ms | 5.3 ms | 7.74× |
| untyped_logic | 79.0 ms | 70.7 ms | 1.12× |
| vector_math | 18.2 ms | 11.2 ms | 1.62× |
| node_properties | 16.0 ms | 16.7 ms | 0.96× |
| engine_calls | 9.4 ms | 9.5 ms | 0.99× |
| typed_builtin | 8.0 ms | 4.2 ms | 1.91× |
| indexing | 31.1 ms | 34.5 ms | 0.90× |
| dynamic_calls | 13.7 ms | 5.5 ms | 2.51× |
| signal_dispatch | 35.9 ms | 37.9 ms | 0.95× |
| typed_calls | 42.7 ms | 4.4 ms | 9.71× |

- The interpreter gains in release (about a third faster), which
  leaves **indexing**, **node_properties**, **engine_calls** and
  **signal_dispatch** gaining least. These are this work's targets, with
  typed_calls and vector_math.

What this work changed:

- **typed_calls:** native entry points: compiled callers pass plain ints,
  floats and bools, with no Variant.
- **indexing:** packed arrays of ints and floats indexed through the
  array, not a Variant per element; Array elements set through the
  engine's indexed setter, not the keyed one.
- **vector_math:** float-vector arithmetic, `length`, `length_squared` and
  `dot` inline, where godot-cpp's code is the engine's (checked bit for bit
  by `tests/conformance/gdnc/inline_math.gd`); `rotated` keeps the engine
  call (sin/cos may differ between platforms' maths libraries).
- **signal_dispatch:** emitting a signal the script declares builds the
  `Signal` directly instead of looking the name up through the engine; the
  bridge finds a called method by the name's identity instead of hashing it
  (each hash and comparison of a godot-cpp StringName is an engine call).
  Now 1.40× faster than the interpreter.
- **dynamic_calls:** the bridge's lookup by identity.

Also new: calls on values of a project script type (`var e: Enemy;
e.hit()`) are direct when no subclass overrides the method.

Not adopted:

- **LTO:** zig 0.17 can link with LTO only for Linux. Its Mach-O linker is
  not LLD, and the Windows LTO link fails. Linux-only bitcode runtime packs
  would add a download for one platform. Revisit when zig supports the
  other two.
- **PGO:** zig 0.17 compiles `-fprofile-instr-generate` but links no
  profiling runtime (no profile is written), and ships no `llvm-profdata`.
  Deferred.
