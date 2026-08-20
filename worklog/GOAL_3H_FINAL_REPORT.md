# Goal 3H — Legacy Kernel / Benchmark Active–Historical Split

## Result

`LEGACY_ACTIVE_HISTORICAL_SPLIT_PASS`

This goal closed ownership and writer boundaries for `ntt/`, `pmul/`, `automorph/`,
`decomp/`, and `benchmark/`.  It did not move or delete legacy evidence and did not
modify algorithms, OpenFHE source, Ara RTL, or the gem5 model.

## Active source closure

- NTT active source/build recipe: `ntt/` and `ntt/Makefile`.
- PMUL active source/build recipe: `pmul/` and `pmul/Makefile`.
- Automorph active source/build recipe: `automorph/` and `automorph/Makefile`.
- Decomp remains the explicit current supporting source root: `decomp/` and
  `decomp/Makefile`.
- Benchmark current harness: `benchmark/*.cpp`, `benchmark/Makefile`, and the new
  `benchmark/run_active.sh`.
- The exact object/include/library closure is recorded in
  `GOAL_3H_BUILD_DEPENDENCY_MAP.tsv`; benchmark still consumes the legacy NTT, PMUL,
  Automorph, and Decomp objects, so those roots were intentionally not moved.

## Writer closure

All legacy PMUL, Automorph, and Benchmark gem5 recipes now route through
`tools/gem5/run_gem5.sh` with a target-specific run id.  The runner owns output under
`runs/development/gem5/<run-id>/`; `benchmark/run_active.sh` owns
`runs/development/benchmark/<run-id>/`.  Dry-running every legacy `run_*` target found
zero commands writing local `m5out`.  No current writer to root `m5out` was found.
Existing `m5out/`, `results/`, `logs/`, and `bin/` content remains in place as frozen or
generated material; it was not deleted.

`tools/gem5/run_gem5.sh` now accepts trailing workload arguments after `--workload`,
preserving legacy target invocation shape while routing output through the canonical
runner.  The benchmark entry supports `--check`, `--build`, `--run`, `--run-id`, and
explicit OpenFHE variants through `tools/openfhe/env.sh`.

## Validation

- `make -n all`: NTT, PMUL, Automorph, Decomp, Benchmark = 5/5 PASS.
- `benchmark/run_active.sh --check`: PASS; source paths, OpenFHE variant/prefix,
  compiler, gem5 mode, and output root are printed.
- Legacy run-target dry-run local-m5out writers: 0.
- Current root-m5out writers: 0.
- Historical evidence deletions/moves: 0.
- New machine-absolute references: 0; the new runner resolves its repository root at
  runtime.

## Archive readiness

Frozen bundles are classified in `GOAL_3H_ARCHIVE_READINESS.tsv` but remain deferred where
date/provenance taxonomy or active dependency is not closed.  In particular, NTT source
must remain active while Benchmark links its objects, and `decomp/` is explicitly kept
active.  This goal therefore performs a split and writer closure, not a visual cleanup.

## Final decision

```text
GOAL 3H RESULT = LEGACY_ACTIVE_HISTORICAL_SPLIT_PASS
NTT ACTIVE SOURCE = ntt/
PMUL ACTIVE SOURCE = pmul/
AUTOMORPH ACTIVE SOURCE = automorph/
DECOMP ACTIVE SOURCE = decomp/
BENCHMARK ACTIVE HARNESS = benchmark/ + benchmark/run_active.sh
BENCHMARK OUTPUT ROOT = runs/development/benchmark/<run-id>/
LEGACY GEM5 LOCAL-M5OUT WRITERS = 0
ROOT M5OUT CURRENT WRITERS = 0
MAKE-N VALIDATION = 5/5 PASS
RUNNER VALIDATION = PASS
FROZEN BUNDLES READY TO ARCHIVE = 0 (readiness recorded; taxonomy/dependency deferred)
TOP-LEVEL ROOTS REMOVED THIS GOAL = 0
FILES MOVED = 0
HISTORICAL EVIDENCE DELETIONS = 0
ALGORITHM MODIFICATIONS = 0
OBSERVER RTL MODIFICATIONS = 0
NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
