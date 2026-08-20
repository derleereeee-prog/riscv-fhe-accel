# Goal 3B — Proven Rebuildable & Cache Cleanup

## Executive result

`PROVEN_GENERATED_CLEANUP_PARTIAL`

Three cleanup items were safely completed. The `.venv-ara` deletion was attempted only after a successful temporary rebuild, then rolled back when the reference audit showed current Ara scripts hardcode `.venv-ara/bin/python` and do not create it automatically. It is restored with the validated Python 3.12 + `numpy==2.5.1` environment. No provenance-required evidence was touched.

## Item results

| Item | Result | Reason |
|---|---|---|
| `.venv-ara` | ROLLED_BACK / RETAINED | Current scripts require existing path; no auto-create contract |
| `.venv-roofline` | DELETED | Temporary exact package rebuild and `validate_v2.py`/`plot_v2.py` checks passed; no current path reader found |
| `research/ara_barrett_vminu_correction/__pycache__/` | DELETED | One confirmed `.pyc`, no non-cache files |
| `report/roofline_ara_fhe/scripts/__pycache__/` | DELETED | 36 confirmed `.pyc`, no non-cache files |

The two cache-only parents were empty afterward and removed with `rmdir`. The report/Roofline evidence itself had already been archived by Goal 2M; no report/data/log/figure evidence was deleted in this Goal.

## Required records

- [cleanup candidate map](GOAL_3B_CLEANUP_CANDIDATE_MAP.tsv)
- [rebuild validation](GOAL_3B_REBUILD_VALIDATION.tsv)
- [deletion manifest](GOAL_3B_DELETION_MANIFEST.tsv)
- [execution log](GOAL_3B_EXECUTION_LOG.tsv)
- [post-cleanup map](GOAL_3B_POSTCLEANUP_MAP.tsv)

## Rebuild and reference validation

Temporary Python 3.12 environments reproduced both package sets. Roofline validation passed all 13 formal rows and produced `roofline_v2_points.tsv` outside the repository. After cleanup, current live references to deleted paths are zero and unknown post-delete references are zero. Remaining references to `report/roofline_ara_fhe/` in old reports, migration records, and historical generator scripts are classified as `HISTORICAL_LITERAL` or `MIGRATION_METADATA`; they are not current workflow readers. `.venv-ara` references resolve because the environment was restored.

The protected roots `gem5-results/`, `results/`, `m5out/`, `data/`, and `logs/` were checked and remain present and unchanged. No active source, external checkout, archive evidence, benchmark, legacy source, or install prefix was modified.

## Totals

```text
FILES DELETED = 4,421
BYTES RECLAIMED = 175,765,538
EMPTY LEGACY ROOTS REMOVED = 2
FILES ROLLED BACK = 0 (the .venv-ara directory was rebuilt before final state)
```

The attempted `.venv-ara` deletion and its restoration are both recorded in the execution log; final filesystem state is the safe retained state.

## Acceptance checks

```text
ALL DELETED CONTENT = proven rebuildable or explicit cache: YES
GENERATED_PROVENANCE_REQUIRED DELETIONS = 0
CANONICAL EVIDENCE DELETIONS = 0
ACTIVE SOURCE DELETIONS = 0
REBUILD VALIDATION = PASS for deleted Roofline environment and cache items; Ara PASS_WITH_RECREATE_PRECONDITION, retained
NEW BROKEN LIVE REFERENCES = 0
UNKNOWN POST-DELETE REFERENCES = 0
UNEXPECTED FILESYSTEM CHANGES = 0
```

## Final decision block

```text
GOAL 3B RESULT = PROVEN_GENERATED_CLEANUP_PARTIAL
REBUILDABLE ENTRIES IDENTIFIED = .venv-ara .venv-roofline
REBUILDABLE ENTRIES DELETED = .venv-roofline

CACHE RESIDUES DELETED = research/ara_barrett_vminu_correction/__pycache__ report/roofline_ara_fhe/scripts/__pycache__
EMPTY LEGACY ROOTS REMOVED = 2
FILES DELETED = 4421
BYTES RECLAIMED = 175765538

GENERATED_PROVENANCE_REQUIRED DELETIONS = 0
CANONICAL EVIDENCE DELETIONS = 0
ACTIVE SOURCE DELETIONS = 0
REBUILD VALIDATION = PASS for deleted items; .venv-ara retained after current-reader failure
NEW BROKEN LIVE REFERENCES = 0
UNKNOWN POST-DELETE REFERENCES = 0
UNEXPECTED FILESYSTEM CHANGES = 0

NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
