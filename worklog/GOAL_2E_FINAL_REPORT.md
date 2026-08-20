# Goal 2E — Active Workspace Construction & Canonical Promotion

## Executive result

`ACTIVE_WORKSPACE_READY`

ModDown A2 and Modular MAC M1 now each have one canonical writable Ara application under `external_repos/ara/apps/`. Frozen research sources, reports, ELF files, logs, and the detached historical worktree were preserved unchanged. Build-resolution validation passed non-destructively with `make -n`; no benchmark replay or algorithm change was performed.

## Promotion result

- ModDown: promoted the frozen `source/moddown_step_a2.c` into `external_repos/ara/apps/fhe_moddown_full_branchless_a2/kernel/moddown_step.c`; initial hash matches exactly (`b4b261b7...f7220`). Historical `main.c`, `moddown_step.h`, and generated input snapshot `data.S` were copied as harness/input evidence. `PROVENANCE.md` records the boundary.
- MAC: promoted frozen `source/poly_mac_rvv_m1.c` into `external_repos/ara/apps/fhe_modular_mac_full_branchless_m1/kernel/poly_mac_rvv.c`; initial hash matches exactly (`3c517b59...2f084`). Historical `main.c`, headers, and generated input snapshot were copied. `pmul/poly_mac_rvv.c` was not used. `PROVENANCE.md` records the boundary.
- Both target directories were absent during preflight; no overwrite conflict occurred.
- Both central Ara Makefile dry-runs exited 0 and resolved source, include, config, link, and output paths. No actual build or cycle replay was run.

## Existing active sources

- Barrett remains `external_repos/ara/apps/fhe_barrett/`; Candidate S equivalence remains `UNPROVEN_CURRENT_EQUIVALENCE`.
- NTT N=1024 remains `external_repos/ara/apps/fhe_ntt_openfhe_n1024/`; I4 source remains unavailable and equivalence is unknown.
- NTT N=4096 remains `external_repos/ara/apps/fhe_ntt_openfhe_n4096/`; main/kernel/data remain hash-identical to the frozen H4 snapshot.
- Poly-MAC/FastKS remains under `research/poly_mac/` as the active phase workspace.

## Frozen evidence integrity

`FROZEN_EVIDENCE_MODIFICATIONS = 0`. No frozen research source, archived report, ELF, log, generated artifact, detached worktree, Ara RTL, observer, or historical provenance was modified, moved, deleted, or overwritten.

The machine-readable records are [promotion manifest](GOAL_2E_PROMOTION_MANIFEST.tsv), [active workspace map](GOAL_2E_ACTIVE_WORKSPACE_MAP.tsv), [source diff audit](GOAL_2E_SOURCE_DIFF_AUDIT.tsv), and [validation](GOAL_2E_VALIDATION.tsv).

## Final decision

```text
GOAL 2E RESULT = ACTIVE_WORKSPACE_READY
BARRETT ACTIVE SOURCE = external_repos/ara/apps/fhe_barrett/
BARRETT RELATION TO CANDIDATE S = UNPROVEN_CURRENT_EQUIVALENCE
NTT N1024 ACTIVE SOURCE = external_repos/ara/apps/fhe_ntt_openfhe_n1024/
NTT N1024 RELATION TO I4 = UNKNOWN; I4 source unavailable
NTT N4096 ACTIVE SOURCE = external_repos/ara/apps/fhe_ntt_openfhe_n4096/
NTT N4096 RELATION TO H4 = PROMOTED_EQUIVALENT_TO_H4 for checked files
MODDOWN ACTIVE SOURCE = external_repos/ara/apps/fhe_moddown_full_branchless_a2/
MODDOWN INITIAL FROZEN→ACTIVE HASH = MATCH
MODDOWN BUILD RESOLUTION = PASS (non-destructive dry-run)
MAC ACTIVE SOURCE = external_repos/ara/apps/fhe_modular_mac_full_branchless_m1/
MAC INITIAL FROZEN→ACTIVE HASH = MATCH
MAC BUILD RESOLUTION = PASS (non-destructive dry-run)
POLY-MAC DEVELOPMENT SOURCE = research/poly_mac/
FROZEN EVIDENCE MODIFICATIONS = 0
UNEXPECTED SOURCE MODIFICATIONS = 0
DUPLICATE WRITABLE CANONICAL SOURCES = NONE
PROJECT_INDEX = PASS
NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
