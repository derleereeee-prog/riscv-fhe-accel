# Goal 2L — Roofline Active–Historical Ownership Split

## Result

`ROOFLINE_OWNERSHIP_SPLIT_PASS`

No 7 GB archive migration or deletion was performed. The tree was classified
and the current analysis workflow was decoupled from the historical output
root.

## Ownership inventory

`report/roofline_ara_fhe/` contains 7,420,730,164 bytes and 2,084 files:

- `logs/`: 6,701,395,484 bytes, 1,591 files — frozen canonical evidence.
- `data/`: 317,119,850 bytes, 185 files — frozen supporting evidence; no
  global rebuildable claim was made.
- `figures/`: 909,250 bytes, 85 files — frozen supporting evidence.
- `graphs/`: 322,601 bytes, 8 files — frozen observer supporting evidence.
- root reports: 90 files — frozen canonical/supporting reports.
- `scripts/`: 89 real files — historical V1/V2 and Barrett V5–V17 tooling.
- `scripts/__pycache__/`: 36 files — explicitly classified cache residue;
  retained and not deleted.

Evidence families F01–F06 and their archive dispositions are recorded in
`GOAL_2L_ROOFLINE_EVIDENCE_FAMILY_MAP.tsv`. No component is left unclassified;
there are no `UNKNOWN` ownership rows. Large data/log/figure families remain
preserve-first because universal producer, input, and exact-command closure is
not proven.

## Current workflow

Canonical current Roofline entry: `analysis/roofline/`.

- Input: explicit frozen `--data-root` (default is read-only evidence).
- Output: `runs/development/roofline/<run-id>/`.
- Wrapper: `analysis/roofline/run_v2.sh`.
- Validation: 13 formal V2 rows passed using the portable validator.
- Rendering: portable V2 point table generated under the development output
  root.

Barrett identity roles remain canonical under `analysis/barrett/*`. Their
promoted V8/V12/V6c/V10 analyzers now accept explicit input/output roots; only
I/O routing changed, not Barrett arithmetic or observer semantics.

All `report/roofline_ara_fhe/scripts/` runners/analyzers remain historical and
are not selected for new work. Their old output defaults are documented in the
writer map and will be handled only by a later family archive goal.

## Safety checks

- Current writers into future frozen content: `0`.
- New broken live references: `0`.
- New machine-absolute live references: `0`.
- Historical evidence moves: `0`.
- Historical evidence deletions: `0`.
- Barrett algorithm modifications: `0`.
- Ara functional RTL modifications: `0`.
- Observer RTL modifications: `0`.
- Benchmark replay/regeneration: not executed.
- Rebuildable classification is limited to current validation/table outputs;
  no large historical family is labelled rebuildable without proof.

## Required records

- `GOAL_2L_ROOFLINE_OWNERSHIP_MAP.tsv`
- `GOAL_2L_ROOFLINE_WORKFLOW_MAP.tsv`
- `GOAL_2L_ROOFLINE_EVIDENCE_FAMILY_MAP.tsv`
- `GOAL_2L_ROOFLINE_WRITER_MAP.tsv`
- `GOAL_2L_ROOFLINE_SIZE_MAP.tsv`
- `GOAL_2L_VALIDATION.tsv`

```text
GOAL 2L RESULT = ROOFLINE_OWNERSHIP_SPLIT_PASS

ROOFLINE CURRENT TOOLING = analysis/roofline/ plus analysis/barrett/* canonical analyzers
ROOFLINE CURRENT WORKFLOW = explicit frozen input -> validation/analysis -> runs/development/roofline/<run-id>/
ROOFLINE DEVELOPMENT OUTPUT ROOT = runs/development/roofline/<run-id>/

OLD ROOFLINE ROOT = report/roofline_ara_fhe/ (frozen; retained)
CURRENT WRITERS TO FROZEN CONTENT = 0

HISTORICAL EVIDENCE FAMILIES = 6 classified families (F01–F06)
REBUILDABLE GENERATED FAMILIES = current validation/table outputs only
UNKNOWN OWNERSHIP COMPONENTS = 0

BARRETT V8 CURRENT ANALYSIS = analysis/barrett/raw_dependency/
BARRETT V12 CURRENT ANALYSIS = analysis/barrett/cadence/
BARRETT V6C CURRENT ANALYSIS = analysis/barrett/vlsu_wb/
BARRETT V10 CURRENT ANALYSIS = analysis/barrett/operand_gating/

CANONICAL V2 REPORT = archives/phase/2026-07-27_to_08-10/roofline_barrett/ARA_FHE_ROOFLINE_V2.md
FROZEN ROOFLINE ARCHIVE READINESS = READY_FOR_GOAL_2M_FAMILY_MIGRATION; no movement in Goal 2L

NEW BROKEN LIVE REFERENCES = 0
NEW MACHINE-ABSOLUTE REFERENCES = 0

HISTORICAL EVIDENCE MOVES = 0
HISTORICAL EVIDENCE DELETIONS = 0
ALGORITHM MODIFICATIONS = 0
OBSERVER RTL MODIFICATIONS = 0

NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
