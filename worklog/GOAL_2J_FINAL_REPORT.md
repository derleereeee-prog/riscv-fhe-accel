# Goal 2J — Poly-MAC/FastKS Active–Frozen Ownership Split

## Executive result

`POLYMAC_OWNERSHIP_SPLIT_PASS`

The writable Poly-MAC/FastKS implementation is now explicitly owned by `external_repos/ara/apps/fhe_fastks_direct/`. The current runner writes only to `runs/development/poly_mac/<run-id>/` and passed L2 build-resolution validation. Active plans and the G2 task were moved to `worklog/poly_mac/`; the remaining `research/poly_mac/` tree is classified frozen evidence and was not archived or deleted.

## Ownership result

- Exactly one writable canonical source: `external_repos/ara/apps/fhe_fastks_direct/`.
- Exactly one current runner: `external_repos/ara/apps/fhe_fastks_direct/run_active.sh`.
- Active plan location: `worklog/poly_mac/plans/`.
- Active G2 subtask: `worklog/poly_mac/g2_barrett_tail/`.
- Development output root: `runs/development/poly_mac/<run-id>/`.
- Frozen evidence root: remaining `research/poly_mac/` files, 124 files / approximately 3.2M.
- Canonical historical result: `archives/phase/2026-07-13_to_07-18/poly_mac/STAGE_CONCLUSIONS.md`.
- Current writers into frozen `research/poly_mac`: 0.

The synthetic `fhe_poly_mac_direct` app remains a frozen experiment harness, not a second writable source. Historical scripts, logs, traces, ELF/dump artifacts, CSVs, and generated evidence remain intact.

## Validation and restrictions

`run_active.sh --check --run-id audit_l2` passed `L2_BUILD_VALIDATED`; no benchmark replay was run. No Poly-MAC algorithm, Ara RTL, observer RTL, historical result, log, generated evidence, or detached worktree was modified or deleted. No Roofline work was started.

```text
GOAL 2J RESULT = POLYMAC_OWNERSHIP_SPLIT_PASS
POLY-MAC ACTIVE SOURCE = external_repos/ara/apps/fhe_fastks_direct/
POLY-MAC ACTIVE RUNNER = external_repos/ara/apps/fhe_fastks_direct/run_active.sh
POLY-MAC ACTIVE PLAN LOCATION = worklog/poly_mac/plans/
POLY-MAC DEVELOPMENT OUTPUT ROOT = runs/development/poly_mac/<run-id>/
FROZEN EVIDENCE ROOT = research/poly_mac/ (remaining 124-file bundle)
CURRENT WRITERS TO FROZEN ROOT = 0
CANONICAL HISTORICAL RESULT = archives/phase/2026-07-13_to_07-18/poly_mac/STAGE_CONCLUSIONS.md
FROZEN BUNDLE ARCHIVE READINESS = READY_FOR_LATER_BUNDLE_MIGRATION
NEW BROKEN LIVE REFERENCES = 0
NEW MACHINE-ABSOLUTE REFERENCES = 0
ALGORITHM MODIFICATIONS = 0
OBSERVER RTL MODIFICATIONS = 0
HISTORICAL EVIDENCE DELETIONS = 0
NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
