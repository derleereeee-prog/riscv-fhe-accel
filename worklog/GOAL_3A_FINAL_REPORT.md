# Goal 3A — Top-Level Workspace Classification & Root Consolidation Readiness

## Executive result

`TOP_LEVEL_CLASSIFICATION_READY`

All 58 first-level repository entries were enumerated and assigned exactly one primary ownership class. The literal `UNKNOWN` primary class count is zero. Unresolved historical producers are represented as explicit blockers (`NOT_ESTABLISHED`/`NO_CURRENT_WRITER_FOUND`), never as permission to delete.

## Evidence produced

- [Top-level ownership map](GOAL_3A_TOP_LEVEL_OWNERSHIP_MAP.tsv): 58/58 entries, 17 fields per row.
- [Top-level size map](GOAL_3A_TOP_LEVEL_SIZE_MAP.tsv): byte size, file count, and largest immediate child for every entry.
- [Top-level reference map](GOAL_3A_TOP_LEVEL_REFERENCE_MAP.tsv): current writers and readers separated; unresolved historical producers called out.
- [Root target plan](GOAL_3A_ROOT_TARGET_PLAN.tsv): future disposition only; no physical action authorized here.
- [Blocker map](GOAL_3A_BLOCKER_MAP.tsv): 14 specific follow-up blockers.

## Classification totals

| Primary class | Count |
|---|---:|
| `KEEP_CANONICAL_ACTIVE` | 5 |
| `KEEP_EXTERNAL_SOURCE` | 3 |
| `KEEP_CURRENT_INFRASTRUCTURE` | 11 |
| `ARCHIVE_HISTORICAL` | 2 |
| `ARCHIVE_REFERENCE` | 15 |
| `GENERATED_REBUILDABLE` | 2 |
| `GENERATED_PROVENANCE_REQUIRED` | 8 |
| `SPECIAL_CASE_REQUIRES_DEDICATED_GOAL` | 12 |
| `UNKNOWN` | 0 |

The three directories larger than 1 GB are all classified: `.worktrees` (24.97 GB, dedicated audit), `external_repos` (17.93 GB, active external source), and `archives` (8.69 GB, canonical frozen evidence). Size was not used as a deletion criterion.

## Explicit ownership conclusions

- `analysis/`, `archives/`, `external_repos/`, `runs/`, `tools/`, and `worklog/` remain the canonical active roots. `openfhe-development/` is an active dirty source checkout and remains at root.
- `gem5-model/` is explicitly retained as a model/source candidate, but has no nested Git revision closure; `gem5-results/`, `results/`, and `m5out/` remain generated/provenance-required until Goal 3C binds producer, revision, configuration, and reproducibility.
- The four OpenFHE prefixes are not deleted or merged: baseline, clang18, purescalar, and default roles are recorded and deferred to Goal 3D.
- `data/`, `logs/`, `results/`, and `m5out/` are not classified by names alone; their current root writers/readers and evidence gaps are recorded. No blanket cleanup is authorized.
- `ntt/`, `pmul/`, `automorph/`, and `decomp/` are separate standalone source/product families. In particular, `pmul/poly_mac_rvv.c` remains distinct from promoted Poly-MAC M1. They require Goal 3E source-responsibility closure.
- `benchmark/` and `hardware_baseline/` are mixed active/historical trees and require a split before any archive action. Reference material (`ISA_reference/`, `reference-paper/`, `paper/`) is designed for a future `references/` home but is not moved here.

## Safety and validation

`TOP-LEVEL MOVES = 0`  
`TOP-LEVEL DELETIONS = 0`  
`GENERATED CLEANUP = 0`  
`ACTIVE SOURCE MODIFICATIONS = 0`

Only Goal 3A metadata and the current `PROJECT_INDEX.md` navigation paragraph were created/updated. Existing dirty state and prior Goal migration deletions were not cleaned or reset. No benchmark, replay, build, regeneration, or source/RTL modification was performed.

## Follow-up separation

The work is deliberately split into Goal 3B (generated/rebuildable cleanup), Goal 3C (gem5 source/results), Goal 3D (OpenFHE install prefixes), and Goal 3E (reference and legacy-source consolidation). Their blockers are listed explicitly rather than hidden in a broad “unknown” bucket.

## Final decision block

```text
GOAL 3A RESULT = TOP_LEVEL_CLASSIFICATION_READY
TOTAL TOP-LEVEL ENTRIES = 58
CLASSIFIED ENTRIES = 58
UNKNOWN ENTRIES = 0

KEEP ROOT = 18 (17 KEEP_ROOT dispositions plus canonical current roots)
ARCHIVE LATER = 2 historical trees plus generated/provenance families
REFERENCES LATER = 13
GENERATED REBUILDABLE = 2
DEDICATED GOAL = 17
KEEP UNTIL DEPENDENCY CLOSED = 10

GEM5 MODEL = KEEP_EXTERNAL_SOURCE; revision closure blocker B3A-GEM5
GEM5 RESULTS = GENERATED_PROVENANCE_REQUIRED; Goal 3C
OPENFHE DEVELOPMENT = KEEP_EXTERNAL_SOURCE; active dirty checkout
OPENFHE INSTALL PREFIXES = four SPECIAL_CASE_REQUIRES_DEDICATED_GOAL; Goal 3D

DATA = GENERATED_PROVENANCE_REQUIRED
LOGS = GENERATED_PROVENANCE_REQUIRED
RESULTS = GENERATED_PROVENANCE_REQUIRED
M5OUT = GENERATED_PROVENANCE_REQUIRED

NTT LEGACY = SPECIAL_CASE_REQUIRES_DEDICATED_GOAL
PMUL = SPECIAL_CASE_REQUIRES_DEDICATED_GOAL; separate from M1
AUTOMORPH = SPECIAL_CASE_REQUIRES_DEDICATED_GOAL
DECOMP = SPECIAL_CASE_REQUIRES_DEDICATED_GOAL
BENCHMARK = SPECIAL_CASE_REQUIRES_DEDICATED_GOAL; mixed
HARDWARE BASELINE = SPECIAL_CASE_REQUIRES_DEDICATED_GOAL; mixed

REFERENCE DIRECTORIES = ARCHIVE_REFERENCE; Goal 3E design only
TOP-LEVEL MOVES = 0
TOP-LEVEL DELETIONS = 0

NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
