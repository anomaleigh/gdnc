# Compiler performance experiments, 20 December 2026

## Release results

Godot 4.8 stable on Apple M4, macOS arm64. The benchmark inputs, iteration counts and timing code were identical across builds. The baseline used the compiler and suite from `80dab46`. Later documentation and harness changes on main were excluded from both sides. Five interpreted runs supplied the reference. The final comparison used eight runs of each compiled export, reversing order on alternating pairs. Each entry is the median of the settled times from those processes. Every pair checked all 94 results against the first run.

Summing the 94 medians gives 771.63 ms before and 664.78 ms after (13.8% less time). This weights expensive tasks more heavily. It does not predict a game's frame rate. The geometric mean relative to the same interpreter timings went from 5.94× to 6.20× across 93 measurable benchmarks. The compiled `grit_sum_to` was below timer resolution.

| Benchmark | Before (ms) | After (ms) | Time change | After vs interpreter |
| --- | ---: | ---: | ---: | ---: |
| game_sieve_untyped | 110.736 | 21.473 | -80.6% | 53.65× |
| game_typed_loops | 2.296 | 1.115 | -51.5% | 10.03× |
| grit_collatz_steps | 26.942 | 16.855 | -37.4% | 46.21× |
| game_casts | 5.159 | 2.112 | -59.0% | 5.31× |
| engine_heap_results | 35.611 | 33.776 | -5.2% | 1.82× |
| game_helpers | 13.254 | 13.024 | -1.7% | 10.19× |
| dynamic_calls | 1.888 | 1.993 | +5.6% | 7.37× |
| engine_object_calls | 4.367 | 4.156 | -4.8% | 2.68× |
| game_sieve | 22.193 | 22.105 | -0.4% | 33.67× |
| game_sieve_array | 49.796 | 49.700 | -0.2% | 18.76× |
| grit_mandelbrot | 2.872 | 2.916 | +1.5% | 66.54× |
| game_packed | 0.592 | 0.589 | -0.6% | 35.51× |
| engine_calls | 6.742 | 6.657 | -1.3% | 1.40× |
| engine_defaults | 9.647 | 9.575 | -0.7% | 1.32× |
| engine_variant_args | 9.992 | 10.107 | +1.1% | 1.56× |
| node_properties | 8.790 | 8.746 | -0.5% | 1.84× |
| grit_self_properties | 16.767 | 16.642 | -0.7% | 1.80× |
| game_ui | 6.093 | 6.125 | +0.5% | 1.66× |
| game_await | 9.482 | 9.377 | -1.1% | 1.10× |
| signal_dispatch | 16.625 | 16.262 | -2.2% | 2.21× |
| grit_build_text | 9.804 | 9.818 | +0.1% | 1.25× |
| grit_spawn_nodes | 14.070 | 14.090 | +0.1% | 1.11× |
| game_duplicate | 9.540 | 9.543 | +0.0% | 1.17× |
| game_instances | 13.409 | 13.602 | +1.4% | 1.73× |

The largest measured slowdown was `dynamic_calls` (+5.6%, 0.105 ms). The generated function bodies for that case and `grit_mandelbrot` were unchanged. The cause is unconfirmed. Small movements can come from code placement and system load. This comparison uses one production layout. The strongest effects on the untyped sieve, typed loops and integer recurrences also appeared in an earlier six-pair comparison.

## What changed

| Area | Result |
| --- | --- |
| Engine calls and properties | Calls on self reuse the inline method cache. Property access on a held RefCounted uses its live reference. Other receivers keep their lifetime checks. |
| Variant boxing | An integer packed-array load feeding a comparison and branch can bypass two temporary Variants. |
| Allocations and copies | Signal emission discards the engine result in place. Integer string lengths need no temporary string. |
| Types across functions | A helper returning or choosing among same-type numeric arguments can preserve their type at the caller. Overrides and mixed arguments retain dynamic arithmetic. |
| Inlining | Small floating-point arithmetic functions join integer ones in release headers for cross-script inlining. Floating-point contraction stays disabled. |
| Strings | A dead temporary in `str(integer).length()` becomes a decimal digit count including the sign. The general formatter was left alone after a custom conversion slowed text building. |
| Untyped containers | An unescaped array built with appends uses native iteration. Dynamic size, length and emptiness queries use the actual receiver type. Other calls keep name lookup. |
| Coroutines and signals | The signal change also applies to signals resuming an await. Frame ownership, one-shot connections, errors and callback order stay with the existing implementation. |
| Loop-invariant checks | The packed comparison checks storage, bounds and empty scratch slots once per span. A failed guard takes the original loop. |
| Profile-guided optimisation | An experimental Apple Clang build trained on the suite lost to its unprofiled Clang control. Five alternating pairs gave summed medians of 662.1 ms without profiling and 738.1 ms with it. Both used the earlier candidate. This experiment was excluded from the compiler changes. |

The additional integer recurrence pass interleaves independent states and allows an isolated wrapping integer counter. A counter that feeds the next state disqualifies the loop. The backend chooses instructions for the target. Assembly inspection found vector byte comparisons on arm64 and x86-64, and independent scalar arithmetic for the grouped arm64 integer recurrence. Only arm64 was timed.
