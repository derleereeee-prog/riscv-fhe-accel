# Goal 2F — Canonical Tooling & Workflow Promotion

## Executive result

`CANONICAL_TOOLING_READY`

Canonical analysis entry points now exist without moving historical scripts or observer RTL. ModDown and MAC have current-development runners that are explicitly not historical replay runners. Promoted analyzer copies initially hash-match their historical origins; historical originals remain in place.

## Canonical tool table

| Measurement/workflow | Canonical entry | Observer | Historical origin | Validation |
|---|---|---|---|---|
| Barrett RAW | `analysis/barrett/raw_dependency/` | V8 | roofline V8 analyzer | L1 static/import/help |
| Barrett cadence | `analysis/barrett/cadence/` | V12 | roofline V12 analyzer | L1 static/import/help |
| Barrett VLSU/WB | `analysis/barrett/vlsu_wb/` | V6c | roofline V6c analyzer | L1 static/import/help |
| Barrett gating | `analysis/barrett/operand_gating/` | V10 | roofline V10 analyzer | L1 static/import/help |
| Candidate S attribution | `analysis/barrett/candidate_s/` | V8/V12 context | `research/ara_barrett_vminu_correction/analyze_v13.py` | L1 static; trace-bound |
| NTT dependency | `analysis/ntt/dependency/` | dependency v1 | dependency closure reducer | L1 static/compile |
| NTT hardware closure | `analysis/ntt/hw_closure/` | hardware closure v1 | hardware closure collector | L1 static/compile |
| ModDown active run | promoted app `run_active.sh` | generic functional | Goal 2E app | L2 build resolution; `--check` pass |
| MAC active run | promoted app `run_active.sh` | generic functional | Goal 2E app | L2 build resolution; `--check` pass |

NTT closeout `collect_results.py` and `verify_closeout.py` remain in their layout-bound historical tree and are documented as frozen-reference tools, not copied merely for aesthetics.

## Workflow and schema closure

- [GOAL_2F_TOOL_PROMOTION_MAP.tsv](GOAL_2F_TOOL_PROMOTION_MAP.tsv) records classification, strategy, hashes, dependencies, schemas, and portability.
- [GOAL_2F_WORKFLOW_MAP.tsv](GOAL_2F_WORKFLOW_MAP.tsv) distinguishes development-only runs from historical evidence and replay claims.
- [GOAL_2F_SCHEMA_MAP.tsv](GOAL_2F_SCHEMA_MAP.tsv) keeps V8/V10/V12/NTT schemas explicit; no universal parser or observer was created.
- [GOAL_2F_VALIDATION.tsv](GOAL_2F_VALIDATION.tsv) records hash, import/compile, runner `--check`, non-destructive build-resolution, and safety checks.
- [tools/observer/README.md](../tools/observer/README.md) is the observer capability/schema index; RTL remains under `external_repos/ara/hardware/tb/`.
- ModDown and MAC runners write only to `runs/development/<capability>/<run-id>/` when run and print source/config/compiler information. They never claim historical cycle reproduction.

## Remaining limitations

Barrett Candidate S exact compile/source state remains incomplete and current-source equivalence remains unproven. NTT N=1024 I4 source is unavailable. ModDown/MAC historical replay remains unvalidated. Observer families remain schema-specialized. These limitations are preserved rather than hidden.

No old script was deleted, no observer RTL was moved or modified, no kernel algorithm or frozen evidence was modified, and no new machine-absolute path was introduced by the promoted tooling/runners.

## Final decision

```text
GOAL 2F RESULT = CANONICAL_TOOLING_READY
BARRETT RAW ANALYSIS = analysis/barrett/raw_dependency/
BARRETT CADENCE ANALYSIS = analysis/barrett/cadence/
BARRETT VLSU/WB ANALYSIS = analysis/barrett/vlsu_wb/
BARRETT GATING ANALYSIS = analysis/barrett/operand_gating/
BARRETT CANDIDATE S ANALYSIS = analysis/barrett/candidate_s/
NTT DEPENDENCY ANALYSIS = analysis/ntt/dependency/
NTT HW CLOSURE ANALYSIS = analysis/ntt/hw_closure/
MODDOWN ACTIVE RUNNER = external_repos/ara/apps/fhe_moddown_full_branchless_a2/run_active.sh
MODDOWN VALIDATION LEVEL = L2_BUILD_VALIDATED
MODDOWN HISTORICAL REPLAY = NO
MAC ACTIVE RUNNER = external_repos/ara/apps/fhe_modular_mac_full_branchless_m1/run_active.sh
MAC VALIDATION LEVEL = L2_BUILD_VALIDATED
MAC HISTORICAL REPLAY = NO
OBSERVER RTL MOVES = NONE
OBSERVER RTL MODIFICATIONS = NONE
FROZEN EVIDENCE MODIFICATIONS = 0
KERNEL ALGORITHM MODIFICATIONS = 0
NEW MACHINE-ABSOLUTE TOOL PATHS = 0
PROJECT_INDEX = PASS
NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
