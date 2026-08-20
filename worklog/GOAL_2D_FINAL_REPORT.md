# Goal 2D — Canonical Active Source Truth Closure

## Executive result

`CANONICAL_SOURCE_TRUTH_PARTIAL`

The source layers are now explicit and the unique navigation entry no longer conflates writable development source with frozen experiment evidence. The result is partial because Barrett current-to-Candidate-S equivalence is unproven and the N=1024 I4 source snapshot is unavailable.

## Capability decisions

| Capability | Writable development source | Frozen canonical source | Evidence | Runner/recipe | Confidence | Remaining ambiguity |
|---|---|---|---|---|---|---|
| Barrett Candidate S | `external_repos/ara/apps/fhe_barrett/` | V13 Candidate S ELF and bound source hash | `research/ara_barrett_vminu_correction/RESULTS.md` | `run_ab.sh`, recipe only | MEDIUM | exact historical compile/source state missing; relation `UNPROVEN_CURRENT_EQUIVALENCE` |
| NTT N=1024 | `external_repos/ara/apps/fhe_ntt_openfhe_n1024/` | archived I4 ELF/artifacts | `archives/phase/2026-08-15/ntt_ilp/RESULTS.md` | historical staircase runner | MEDIUM | I4 source snapshot absent; current app must not substitute |
| NTT N=4096 | `external_repos/ara/apps/fhe_ntt_openfhe_n4096/` | `research/ara_ntt_final_closeout/runs/n4096/BEST/source/` | archived H4 closeout | `run_all.sh`, `verify_closeout.py` | HIGH | hashed source files identical; environment still matters |
| ModDown A2 | NONE | frozen `research/.../source/moddown_step_a2.c` | `RESULTS.md` | `REPRODUCTION_RECIPE.md` | HIGH | no writable canonical source |
| MAC M1 | NONE | frozen `research/.../source/poly_mac_rvv_m1.c` | `RESULTS.md` | `REPRODUCTION_RECIPE.md` | HIGH | standalone `pmul` implementation is separate |
| Poly-MAC/FastKS | `research/poly_mac/` | archived stage conclusion | archive report | phase runners | HIGH | archive is read-only |
| Ara baseline | `external_repos/ara/` | historical archive report | archive synthesis | benchmark runners | HIGH | gem5/Ara distinction remains |
| Roofline | `report/roofline_ara_fhe/scripts/` | archived V2 report | archive V2 | original-cwd scripts | HIGH | path-sensitive scripts |

## Outputs and consistency

- `worklog/CANONICAL_SOURCE_TRUTH_MAP.tsv` separates development and frozen layers.
- `worklog/SOURCE_LAYER_RELATION_MAP.tsv` records hash identity, snapshots, separate implementations, and substitution safety.
- `worklog/GOAL_2D_CONFLICT_AUDIT.tsv` cross-checks PROJECT_INDEX, active maps, binding metadata, observer map, relation metadata, and Goal 2C; unresolved canonical metadata conflicts: **0**.
- `PROJECT_INDEX.md` and `worklog/ACTIVE_CAPABILITY_MAP.tsv` now use explicit writable/frozen columns.
- No active source moves, observer moves, script moves, rebuilds, or functional source modifications were performed.

## Final decision

```text
GOAL 2D RESULT = CANONICAL_SOURCE_TRUTH_PARTIAL
PROJECT_INDEX = PASS
BARRETT DEVELOPMENT SOURCE = external_repos/ara/apps/fhe_barrett/
BARRETT FROZEN CANDIDATE S SOURCE = research/ara_barrett_vminu_correction/runs/v13_candidate_s/app.elf + bound source hash
BARRETT SOURCE RELATION = UNPROVEN_CURRENT_EQUIVALENCE
NTT N1024 DEVELOPMENT SOURCE = external_repos/ara/apps/fhe_ntt_openfhe_n1024/
NTT N1024 CANONICAL I4 EVIDENCE = archives/phase/2026-08-15/ntt_ilp/RESULTS.md
NTT N4096 DEVELOPMENT SOURCE = external_repos/ara/apps/fhe_ntt_openfhe_n4096/
NTT N4096 FROZEN H4 SOURCE = research/ara_ntt_final_closeout/runs/n4096/BEST/source/
NTT N4096 SOURCE RELATION = IDENTICAL_HASH for main/kernel/data
MODDOWN DEVELOPMENT STATUS = NO_CANONICAL_WRITABLE_SOURCE
MODDOWN CANONICAL FROZEN SOURCE = research/ara_moddown_full_branchless_v2/source/moddown_step_a2.c
MAC DEVELOPMENT STATUS = NO_CANONICAL_WRITABLE_SOURCE
MAC CANONICAL FROZEN SOURCE = research/ara_modular_mac_full_branchless_v1/source/poly_mac_rvv_m1.c
UNRESOLVED CANONICAL CONFLICTS = 0
ACTIVE SOURCE MOVES = NONE
FUNCTIONAL SOURCE MODIFICATIONS = NONE
NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
