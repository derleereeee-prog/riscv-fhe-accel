# Goal 2M — Roofline Historical Evidence Family Migration

## Executive result

`ROOFLINE_FAMILY_MIGRATION_PASS`

The prepared family copies were validated and the non-cache historical source
components were removed only after count/size/hash checks. No current tooling,
development output, Ara source, or observer RTL was moved.

## Migration results

| Family | Result | Files | Bytes |
|---|---|---:|---:|
| F01 formal V2 baseline | PASS | 148 | 5,750,480 |
| F02 V1 ceilings/mixed-work | PASS | 100 | 3,885,816 |
| F03 Barrett V5–V17 evidence | PASS | 1,335 | 6,948,120,006 |
| F04 V2b/V2c/V2d evidence | PASS | 390 | 9,863,964 |
| F05 NTT/independent probes | PASS | 75 | 453,109,898 |
| F06 `__pycache__` | PASS_EXCLUDED_CACHE | 36 | 539,364 |

Archived evidence totals: **2,048 files, 7,420,730,164 bytes**.

Archive root:

`archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/`

F01–F05 are under `families/F01` through `families/F05`; historical scripts
are under `historical_tooling/scripts/`. F06 remains at the old root as the
explicitly excluded cache residue. No cache was deleted.

## Integrity and references

- Critical source/ELF/CSV/report hashes: `YES`.
- Per-family count and logical-size checks: `PASS`.
- New broken live references: `0`.
- Stale current references to the old evidence root: `0`.
- New machine-absolute live references: `0`.
- Canonical V2 report was not duplicated.
- Its archive-relative F01/F04 links resolve.
- Historical origin literals and provenance records were preserved.

Promoted V8, V10, V12 and V6c analyzers consumed the migrated F03 inputs in
read-only smoke tests. V8 reported 16,384 direct edges at 68,791 cycles; V12
reported zero assertions with the expected A–E cadence; V6c reported exact
8,192 load-use and 4,096 store-consume closures. No simulation or benchmark
replay was run.

## Protected content

- `analysis/roofline/` and `analysis/barrett/*`: untouched except approved
  input-root/output-root path updates.
- `runs/development/roofline/`: untouched by migration; smoke outputs remain
  development products.
- Ara functional RTL and observer RTL: unchanged.
- Barrett algorithm and research conclusions: unchanged.
- Historical evidence loss: `0`.

## Final decision

```text
GOAL 2M RESULT = ROOFLINE_FAMILY_MIGRATION_PASS

F01 = PASS
F02 = PASS
F03 = PASS
F04 = PASS
F05 = PASS
F06 = PASS (EXCLUDED_CACHE; DELETE=NO)

FAMILIES MIGRATED = F01 F02 F03 F04 F05
FAMILIES ROLLED BACK = NONE

OLD ROOFLINE ROOT STATUS = FROZEN EVIDENCE MIGRATED; 36 __pycache__ files remain by explicit exclusion
NEW ARCHIVE ROOT = archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/

ARCHIVED FILE COUNT = 2048
ARCHIVED LOGICAL SIZE = 7420730164 bytes
CRITICAL HASH MATCH = YES

CURRENT WRITERS TO ARCHIVED CONTENT = 0

NEW BROKEN LIVE REFERENCES = 0
STALE CURRENT REFERENCES = 0
NEW MACHINE-ABSOLUTE REFERENCES = 0

HISTORICAL EVIDENCE LOSS = 0
CANONICAL ANALYSIS LOGIC MODIFICATIONS = I/O/path only
BARRETT ALGORITHM MODIFICATIONS = 0
OBSERVER RTL MODIFICATIONS = 0
UNEXPECTED FILESYSTEM CHANGES = 0

NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
