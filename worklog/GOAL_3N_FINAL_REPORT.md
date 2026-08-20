# Goal 3N — Legacy Kernel Historical Payload Extraction

## Result

`LEGACY_KERNEL_PAYLOAD_SPLIT_PARTIAL_PRESERVE`

The four active roots were audited against Goal 3H without repeating build archaeology. Active files are explicitly protected; all remaining files are classified with no `UNKNOWN`. Goal 3H/3L provide no legal archive target for these payload families, so the historical payload is preserved in place rather than moved speculatively.

## Classification and disposition

| Root | Files | Bytes | Active protected | Preserve/generated payload | Before → after |
|---|---:|---:|---:|---:|---:|
| `ntt/` | 15 | 1,293,436 | 7 | 8 | unchanged |
| `pmul/` | 36 | 4,544,874 | 15 | 21 | unchanged |
| `automorph/` | 31 | 1,621,338 | 10 | 21 | unchanged |
| `benchmark/` | 125 | 894,641,977 | 23 | 102 | unchanged |

Total audited: 207 files, 902,101,625 bytes. Classes include generated build output, frozen logs/results/scripts, current generated inputs, and G12/G13/G17 frozen preserve-in-place m5out. No cache or stale generated item met a deletion gate; generated/cache deletions = 0.

## Validation

`make -n all`: **5/5 PASS** (`ntt`, `pmul`, `automorph`, `decomp`, `benchmark`). `benchmark/run_active.sh --check`: **PASS**. Pre/post hashes and sizes: unchanged. Local legacy m5out writers: 0. Root m5out writers: 0. `decomp/` was not modified. G12/G13/G17 were read and recorded only.

No algorithm, gem5 model, OpenFHE, observer RTL, or external Ara changes were made. No benchmark, simulation, or rebuild was run. New broken live references = 0; unknown old-path references = 0.

## Required state

```text
ACTIVE NTT SOURCE PRESERVED = YES
ACTIVE PMUL SOURCE PRESERVED = YES
ACTIVE AUTOMORPH SOURCE PRESERVED = YES
ACTIVE BENCHMARK HARNESS PRESERVED = YES
DECOMP MODIFICATIONS = 0
G12/G13/G17 PRESERVE-IN-PLACE CONTENT MODIFICATIONS = 0
UNKNOWN COMPONENTS = 0
TOP-LEVEL ROOTS REMOVED = NONE
```

Detailed per-file evidence is in `GOAL_3N_ACTIVE_PROTECTED_MAP.tsv`, `GOAL_3N_LEGACY_PAYLOAD_MAP.tsv`, `GOAL_3N_PREMOVE_MANIFEST.tsv`, `GOAL_3N_INTEGRITY.tsv`, and `GOAL_3N_CLEANUP_MAP.tsv`. No physical archive transaction was authorized by the existing readiness maps.

`GOAL 3N RESULT = LEGACY_KERNEL_PAYLOAD_SPLIT_PARTIAL_PRESERVE`
