# Goal 3P — Standalone Kernel Subsystem Relocation

## Result

`STANDALONE_SUBSYSTEM_RELOCATION_PASS`

The complete standalone subsystem was relocated as one active, owned tree:

```text
standalone/
├── benchmark/
└── kernels/
    ├── ntt/
    ├── pmul/
    ├── automorph/
    └── decomp/
```

Old root directories `ntt/`, `pmul/`, `automorph/`, `decomp/`, and `benchmark/` are absent. No archive movement, algorithm change, benchmark replay, gem5 simulation, or OpenFHE rebuild occurred.

## Identity and path changes

The pre-move manifest covers 230 files. All 230 destination relative paths exist and passed integrity validation: 224 are byte-identical and six are approved `PATH_LAYOUT_CHANGE_ONLY` rewrites (`Makefile` in each kernel, benchmark `Makefile`, benchmark `run_active.sh`). The rewrites introduce Makefile-location-derived `PROJECT_ROOT`, `STANDALONE_ROOT`, and `KERNEL_ROOT` resolution; no literal machine-absolute path was added.

G12 (`automorph/m5out`), G13 (`benchmark/m5out`), and G17 (`pmul/m5out`) each remain with their owner under `standalone/` and are byte-identical to their pre-move content.

## Validation

- `make -n all`: 5/5 PASS under the five new directories.
- `standalone/benchmark/run_active.sh --check`: PASS.
- gem5 path check using `standalone/benchmark/bin/small/bench_add`: PASS.
- OpenFHE prefix checks: current, baseline, clang18, purescalar: 4/4 PASS.
- Legacy gem5 target dry-runs: PASS; canonical runner use retained; old root paths and local/root m5out writers are 0.
- New broken live references: 0. Unknown old-path references: 0; remaining old path matches are historical literals or provenance metadata.

## Navigation

Updated current metadata: `PROJECT_INDEX.md`, `FINAL_ROOT_STATE.tsv`, `ACTIVE_CAPABILITY_MAP.tsv`, `SCRIPT_CAPABILITY_MAP.tsv`, `CANONICAL_SOURCE_TRUTH_MAP.tsv`, and `CANONICAL_ASSET_MAP.tsv`. Historical Goal maps and reports preserve their historical paths.

```text
GOAL 3P RESULT = STANDALONE_SUBSYSTEM_RELOCATION_PASS

OLD ntt ROOT = absent
OLD pmul ROOT = absent
OLD automorph ROOT = absent
OLD decomp ROOT = absent
OLD benchmark ROOT = absent

standalone/kernels/ntt = present
standalone/kernels/pmul = present
standalone/kernels/automorph = present
standalone/kernels/decomp = present
standalone/benchmark = present

CONTENT LOSS = 0
MAKE-N = 5/5 PASS
BENCHMARK RUNNER CHECK = PASS
GEM5 PATH CHECK = PASS
OPENFHE CHECK = 4/4 PASS
G12/G13/G17 HASH MATCH = YES
NEW BROKEN LIVE REFERENCES = 0
UNKNOWN OLD-PATH REFERENCES = 0
ALGORITHM MODIFICATIONS = 0
```
