# Pre-Extension Benchmark Baseline

Date: 2026-07-07

This note defines what we should benchmark before proposing any ISA or hardware extension.

## Core Decision

Before designing an ISA extension, we need a fixed "original RVV version" baseline.

This baseline is not scalar OpenFHE. It is our current best RVV software implementation running on the current Rodrigues-compatible gem5 RVV setup.

In plain words:

- Scalar baseline answers: how much does RVV software help over no vectorization?
- Auto-vectorization baseline answers: how much does hand-written RVV help over the compiler?
- Pre-extension RVV baseline answers: what remains slow after our best RVV software work, before adding new hardware?

The hardware-extension stage should use the third one as the starting point.

## Baseline Definition

The pre-extension baseline should be:

| Item | Choice |
|---|---|
| Simulator | current gem5 v24.1.0.2 setup |
| CPU model | current Rodrigues-compatible O3 RVV model |
| VLEN | 512 |
| Software | current hand-written RVV injected OpenFHE/TFHE implementation |
| Extension status | no new custom ISA/hardware behavior |
| Main metric | gem5 cycles |
| Secondary metrics | profile breakdown, instruction mix, memory/permutation/multiply sensitivity |

This is the "before" point for any future ISA extension experiment.

## Benchmark Suite

We should keep two levels: end-to-end workloads and kernel-level probes.

### End-To-End Workloads

| Workload | Existing target | Why keep it |
|---|---|---|
| CKKS `EvalMult(ct, pt)` | `benchmark/bench_pmul.cpp` | NTT + modular multiplication path. |
| CKKS `EvalRotate` | `benchmark/bench_rotate.cpp` | Automorphism + keyswitch; central to BSGS MatVec. |
| CKKS MatVec-64 | `benchmark/bench_matvec_load.cpp` | Real composition of rotate/multiply/add. |
| TFHE blind rotation / bootstrap core | `benchmark/bench_tfhe_core.cpp`, `bench_blindrotate.cpp` | Shows TFHE-side relevance, not only CKKS. |

These are the numbers that justify whether the extension matters to real FHE workloads.

### Kernel / Microbenchmarks

| Kernel | Existing target | Hardware question |
|---|---|---|
| NTT | `benchmark/bench_ntt_native.cpp`, `bench_ntt_j_vec.cpp` | Arithmetic vs layout/stride cost. |
| Barrett / pointwise multiply | `pmul/bench_barrett.c`, `pmul/bench_poly_mac.c` | Modular multiply/reduction datapath. |
| Automorphism | `automorph/bench_automorph.c` | Gather/scatter + in-register permutation. |
| Signed digit decomposition | `benchmark/bench_signed_decomp.cpp` | Keyswitch decomposition cost. |
| Keyswitch profile | `benchmark/bench_ks_profile.cpp` | Residual breakdown inside `EvalRotate`. |

These are the numbers that tell us where a hardware extension should attach.

## Why This Matters For ISA Extension

An ISA extension needs a clean before/after comparison.

The "before" should already include:

- hand-written RVV NTT,
- hand-written RVV Barrett,
- scalar-broadcast Barrett,
- RVV ModAdd/ModSub,
- RVV Automorphism,
- RVV basis-switch/decomposition pieces that are already implemented.

Otherwise, we risk claiming a hardware-extension speedup that actually comes from unfinished software vectorization.

## Known Baseline Signals

From current project notes, the main remaining signals are:

- `EvalRotate` still has a substantial keyswitch/framework component after RVV injection.
- `automorph_rvv` explicitly uses `vloxei64 + vrgather + vsoxei64`.
- older/alternative NTT paths expose `vrgather`, `vlse`, and `vsse` costs.
- simple `EvalAdd` is not a useful extension target because compiler/RVV software already handles it well.
- modular multiply/reduction remains important for NTT, keyswitch, and TFHE paths.

So the first extension candidates should be evaluated against measured evidence from:

- multiply/reduction-heavy kernels,
- memory/address-generation-heavy kernels,
- permutation/layout-transform-heavy kernels.

## Immediate Task

The next step should not be designing the instruction.

The next step should be a reproducible benchmark snapshot:

1. Rebuild current scalar, auto-vectorized, and hand-written RVV binaries where applicable.
2. Run the pre-extension RVV binaries on the current gem5 config.
3. Save cycles, gem5 stats, and profile output under a dated result directory.
4. Produce a compact table: end-to-end cycles + kernel breakdown.
5. Only then discuss which hardware block is worth extending.

Suggested output directory:

`results/pre_extension_baseline_2026_07/`

Suggested report:

`report/REPORT_2026-07_PRE_EXTENSION_BASELINE.md`

## What Counts As Success

We are ready to discuss ISA extension only after we can answer:

1. What is the best current RVV cycle count for each target workload?
2. Which kernels dominate after all current RVV software optimizations?
3. How much of the remaining time is arithmetic, memory movement, or permutation/layout work?
4. Which result is stable enough to be used as the "before" number?

Until then, Ara2 and DUTH are useful references, but not yet the main task.
