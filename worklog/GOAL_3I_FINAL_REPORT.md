# Goal 3I — Hardware Baseline Historical Bundle Closure

## Result

`HARDWARE_BASELINE_ARCHIVE_READY_DEFERRED`

`hardware_baseline/` is confirmed historical experiment infrastructure with no current
reader or writer.  The bundle was fully inventoried and provenance-preserved in place, but
physical archive/removal is deferred because the existing archive taxonomy does not
reliably cover the complete 2026-07-07 through 2026-07-17 content span.  No invented date
range or second archive root was created.

## Preflight and composition

- Current executable readers: 0.
- Current executable writers: 0.
- Root and legacy local `m5out` writers: 0 (closed by Goal 3H).
- Files: 217; logical bytes: 574,140.
- 9 method/report documents, 6 historical batch scripts, and 202 logs/status/pid records.
- `UNKNOWN = 0`; every file is classified in the ownership map.
- Historical scripts remain frozen tooling and were not promoted to `tools/` or `analysis/`.

The existing `archives/phase/2026-07-07_to_07-12/ara2_baseline/` taxonomy contains the
baseline synthesis report, but it cannot safely represent the later 07-13–07-17 scripts
and logs as one phase.  Therefore the migration gate is explicitly
`DEFER_NO_TAXONOMY`.

## Safety

- No synthesis, replay, benchmark, Ara run, or result regeneration was performed.
- No RTL, OpenFHE source, active benchmark source, gem5 model, or protected root changed.
- No historical evidence was deleted.
- No archive existing evidence was modified.
- All 217 original SHA-256 values are recorded in the pre-move manifest and integrity map;
  archive-side hashes are intentionally `NOT_COPIED` because the taxonomy gate did not
  pass.

## Current navigation

`PROJECT_INDEX.md`, `worklog/ACTIVE_CAPABILITY_MAP.tsv`, and
`worklog/DOCUMENT_RELATION_MAP.tsv` now identify `hardware_baseline/` as a frozen
historical harness with deferred archive taxonomy.  Historical reports and worklogs keep
their original path literals.

## Final decision

```text
GOAL 3I RESULT = HARDWARE_BASELINE_ARCHIVE_READY_DEFERRED
OLD ROOT = hardware_baseline/
ROLE = HISTORICAL EXPERIMENT HARNESS
CURRENT READERS = 0
CURRENT WRITERS = 0
ARCHIVE TAXONOMY = DEFER_NO_TAXONOMY
NEW ARCHIVE ROOT = NONE
FILES INVENTORIED = 217
BYTES INVENTORIED = 574140
CRITICAL HASH MATCH = RECORDED; NO COPY PERFORMED
OLD ROOT REMOVED = NO
HISTORICAL EVIDENCE LOSS = 0
SYNTHESIS/REPLAY = 0
ACTIVE SOURCE MODIFICATIONS = 0
ARA RTL MODIFICATIONS = 0
ROOT M5OUT CURRENT WRITERS = 0
LEGACY LOCAL-M5OUT CURRENT WRITERS = 0
NEW BROKEN LIVE REFERENCES = 0
STALE CURRENT REFERENCES = 0
NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
